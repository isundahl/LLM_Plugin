#!/usr/bin/env python3
"""Prepare one pinned native Pocket DLL build. Never copies model weights.

Requires an already downloaded/extracted official v4.0.1 source tree, Rust,
MSVC and CMake. Network access is only needed by Cargo at build time.
"""
from pathlib import Path
import argparse
import hashlib
import json
import shutil
import subprocess

def write_changed(path, data):
    if isinstance(data, str):
        data = data.encode('utf-8')
    if not path.exists() or path.read_bytes() != data:
        path.write_bytes(data)

p = argparse.ArgumentParser()
p.add_argument('--upstream', required=True, type=Path)
p.add_argument('--install', action='store_true')
p.add_argument('--licenses-only', action='store_true', help='Refresh notices for the already installed DLL; do not relink or replace it')
a = p.parse_args()
plugin = Path(__file__).resolve().parents[1]
project = plugin.parents[1]
subprocess.run(['powershell', '-NoProfile', '-ExecutionPolicy', 'Bypass', '-File',
    str(plugin / 'Scripts/CheckMaintainerStorage.ps1')], check=True)
third_party = plugin / 'Source/ThirdParty/PocketTts'
work = project / 'Saved/Native/PocketTts-v4.0.1'
work.mkdir(parents=True, exist_ok=True)
for name in ('Cargo.toml', 'lib.rs'):
    write_changed(work / name, (third_party / 'Bridge' / name).read_bytes())
if (third_party / 'Bridge/Cargo.lock').exists():
    write_changed(work / 'Cargo.lock', (third_party / 'Bridge/Cargo.lock').read_bytes())
upstream = a.upstream.resolve()
modules = ('audio', 'config', 'defaults', 'model', 'rng', 'text', 'tokenizer', 'weights')
source_hashes = {f'rust/src/{name}.rs': hashlib.sha256((upstream / 'rust/src' / f'{name}.rs').read_bytes()).hexdigest() for name in modules}
config_relative = 'pocket_tts/config/english_18m_refl_2026-10.yaml'
source_hashes[config_relative] = hashlib.sha256((upstream / config_relative).read_bytes()).hexdigest()
existing_manifest = third_party / 'VERSION.json'
if existing_manifest.exists():
    expected = json.loads(existing_manifest.read_text()).get('source_hashes')
    if expected and source_hashes != expected:
        raise RuntimeError('Upstream source differs from the pinned revision-owned artifact')
for name in modules:
    source = (upstream / 'rust/src' / f'{name}.rs').read_text(encoding='utf-8')
    if name == 'config':
        embedded = (upstream / 'pocket_tts/config/english_18m_refl_2026-10.yaml').read_text(encoding='utf-8')
        source = source.replace('include!(concat!(env!("OUT_DIR"), "/embedded.rs"));',
            'const CONFIGS: &[(&str, &str)] = &[("english_18m_refl_2026-10", ' + json.dumps(embedded, ensure_ascii=False) + ')];')
    if name == 'rng':
        source += '''
impl NoiseRng {
    pub fn request_seed(&mut self, value: i32) {
        self.rng = if value < 0 { rand::rngs::StdRng::from_os_rng() }
            else { rand::rngs::StdRng::seed_from_u64(value as u64) };
    }
}
'''
    if name == 'model':
        # Bound the latent producer rather than accumulating an unbounded queue.
        source = source.replace('std::sync::mpsc::channel::<Option<Tensor<Q::T, Q::B>>>()',
            'std::sync::mpsc::sync_channel::<Option<Tensor<Q::T, Q::B>>>(2)')
        source = source.replace('&std::sync::mpsc::Sender<Option<Tensor<Q::T, Q::B>>>',
            '&std::sync::mpsc::SyncSender<Option<Tensor<Q::T, Q::B>>>')
        # The host's audio cap is authoritative, not the upstream token heuristic.
        source = source.replace('let max_gen_len = self.estimate_max_gen_len(tokens.len());',
            'let max_gen_len = (60.0 * self.config.mimi.frame_rate).ceil() as usize;')
        source += '''
impl<Q: CpuBackend> TtsModel<Q> {
    pub fn get_local_voice_bounded(&self, path: &str, seconds: f32) -> Result<VoiceState<Q>> {
        let path = crate::download::download_if_necessary(path)?;
        let (mut audio, rate) = crate::audio::audio_read(&path)?;
        audio.truncate((seconds * rate as f32) as usize);
        if audio.is_empty() { bail!("empty voice reference") }
        let audio = ptts::audio::resample(audio, rate as usize, self.sample_rate())?;
        let audio = crate::audio::end_on_pause(&audio, self.sample_rate());
        self.state_for_audio(&audio)
    }
    pub fn set_request_seed(&self, seed: i32) -> Result<()> {
        self.rng.lock().map_err(|_| anyhow::anyhow!("Pocket RNG poisoned"))?.request_seed(seed);
        Ok(())
    }
}
'''
    write_changed(work / f'{name}.rs', source)
# There is deliberately no HTTP, token lookup or Hugging Face implementation in
# the embedded binary. Fail locally instead of silently downloading assets.
write_changed(work / 'download.rs', '''
use anyhow::{Result, bail};
use std::path::{Path, PathBuf};
pub fn download_if_necessary(value: &str) -> Result<PathBuf> {
    let path = Path::new(value);
    if !path.is_absolute() || !path.is_file() {
        bail!("Pocket requires an existing absolute local file: {value}")
    }
    Ok(path.to_path_buf())
}
''')
command = ['cargo', 'build', '--release', '--lib', '--manifest-path', str(work / 'Cargo.toml')]
if (work / 'Cargo.lock').exists():
    command.append('--locked')
if not a.licenses_only:
    subprocess.run(command, check=True)
binary = (third_party / 'Bin/Win64/local_pocket_tts.dll' if a.licenses_only
    else work / 'target/release/local_pocket_tts.dll')
if a.install:
    destination = third_party / 'Bin/Win64/local_pocket_tts.dll'
    destination.parent.mkdir(parents=True, exist_ok=True)
    if destination.exists() and destination.read_bytes() != binary.read_bytes():
        raise RuntimeError('Existing native DLL differs; preserve/review it before replacing')
    if binary != destination:
        shutil.copy2(binary, destination)
    shutil.copy2(work / 'Cargo.lock', third_party / 'Bridge/Cargo.lock')
    for license in ('LICENSE',):
        shutil.copy2(upstream / license, third_party / f'UPSTREAM_{license}')
    manifest = {'upstream': 'https://github.com/kyutai-labs/pocket-tts', 'tag': 'v4.0.1',
        'source_hashes': source_hashes,
        'ptts_revision': '7efa26973f81bba42cf2ace8da2c1eb9b605d54d',
        'runtime': 'embedded INT8 Q80F32 / english_18m_refl_2026-10',
        'dll_sha256': hashlib.sha256(binary.read_bytes()).hexdigest(),
        'offline_only': True, 'abi': 1}
    (third_party / 'VERSION.json').write_text(json.dumps(manifest, indent=2) + '\n', encoding='utf-8')
    metadata = json.loads(subprocess.check_output(['cargo', 'metadata', '--offline', '--locked', '--filter-platform', 'x86_64-pc-windows-msvc',
        '--format-version', '1', '--manifest-path', str(work / 'Cargo.toml')], text=True))
    inventory = ['# Embedded Pocket dependency notices', '',
        'Exact dependency versions are locked in Bridge/Cargo.lock. Unmodified corresponding',
        'crate sources are available from each source link below; the pinned ptts Git source',
        'is identified in VERSION.json. Native dependency terms remain independent of the plug-in license.', '',
        'This inventory conservatively includes build dependencies as well as runtime dependencies.', '']
    for package in sorted(metadata['packages'], key=lambda x: (x['name'], x['version'])):
        if package['name'] == 'local-pocket-tts':
            continue
        source = package['source'] or ''
        url = ('https://crates.io/api/v1/crates/' + package['name'] + '/' + package['version'] + '/download'
            if source.startswith('registry+') else 'https://github.com/gabrieldemarmiesse/xn-ptts/tree/7efa26973f81bba42cf2ace8da2c1eb9b605d54d')
        inventory.append('- **' + package['name'] + ' ' + package['version'] + '**: ' + str(package['license']) + '; [source](' + url + ')')
        base = Path(package['manifest_path']).parent
        for path in base.iterdir():
            if path.is_file() and path.name.lower().startswith(('license', 'licence', 'copying', 'notice')):
                dest = third_party / 'DependencyLicenses' / (package['name'] + '-' + package['version']) / path.name
                dest.parent.mkdir(parents=True, exist_ok=True)
                shutil.copy2(path, dest)
    (third_party / 'DEPENDENCY_NOTICES.md').write_text('\n'.join(inventory) + '\n', encoding='utf-8')
print(binary)
