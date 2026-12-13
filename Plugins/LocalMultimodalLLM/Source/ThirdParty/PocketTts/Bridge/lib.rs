// Copyright 2026 Ian Sundahl, VolleyWorks Studios. SPDX-License-Identifier: Apache-2.0
// Thin, local-files-only ABI around Kyutai Pocket v4.0.1 (MIT).
// Upstream modules are prepared by BuildPocketRuntime.ps1, not handwritten replicas.
mod audio;
mod config;
mod defaults;
mod download;
mod model;
mod rng;
mod text;
mod tokenizer;
mod weights;

use anyhow::{Result, bail};
use model::{TtsModel, VoiceState, LoadOptions};
use std::collections::VecDeque;
use std::ffi::{CStr, c_char, c_void};
use std::panic::{catch_unwind, AssertUnwindSafe};
use std::path::Path;
use std::sync::OnceLock;
use std::sync::atomic::{AtomicBool, Ordering};
type Q = xn::quantized::Q80F32;

pub struct Runtime {
    model: TtsModel<Q>,
    // Caller serializes each handle. One shared handle serves all NPCs.
    voices: VecDeque<(String, VoiceState<Q>)>,
}

unsafe fn string<'a>(p: *const c_char) -> Result<&'a str> {
    if p.is_null() { bail!("null UTF-8 string") }
    Ok(unsafe { CStr::from_ptr(p) }.to_str()?)
}
unsafe fn write_error(out: *mut c_char, size: usize, message: &str) {
    if !out.is_null() && size > 0 {
        let n = message.len().min(size - 1);
        unsafe {
            std::ptr::copy_nonoverlapping(message.as_ptr(), out.cast(), n);
            *out.add(n) = 0;
        }
    }
}
fn guarded(out: *mut c_char, size: usize, work: impl FnOnce() -> Result<()>) -> i32 {
    let result = catch_unwind(AssertUnwindSafe(work));
    match result {
        Ok(Ok(())) => 0,
        Ok(Err(e)) => { unsafe { write_error(out, size, &format!("{e:#}")) }; -1 }
        Err(_) => { unsafe { write_error(out, size, "Pocket native runtime panicked; reinitialize it") }; -1 }
    }
}

#[unsafe(no_mangle)]
pub extern "C" fn local_pocket_abi_version() -> u32 { 1 }

/// Local model directory contains model.safetensors and tokenizer.model.
/// No HF token, Python, executable, server, or network access is used.
#[unsafe(no_mangle)]
pub unsafe extern "C" fn local_pocket_create(directory: *const c_char, threads: u32,
    out_handle: *mut *mut Runtime, error: *mut c_char, size: usize) -> i32 {
    if !out_handle.is_null() { unsafe { *out_handle = std::ptr::null_mut() }; }
    guarded(error, size, || {
        if out_handle.is_null() { bail!("null output handle") }
        let directory = Path::new(unsafe { string(directory)? });
        let weights = directory.join("model.safetensors");
        let tokenizer = directory.join("tokenizer.model");
        if !weights.is_file() || !tokenizer.is_file() { bail!("Pocket 18.2M needs local model.safetensors and tokenizer.model") }
        static THREADS: OnceLock<usize> = OnceLock::new();
        let requested = threads.clamp(1, 16) as usize;
        let actual = *THREADS.get_or_init(|| { xn::set_num_threads(requested); requested });
        if actual != requested { bail!("Pocket CPU pool already uses {actual} threads; use the same count for shared runtimes") }
        let (mut config, _) = config::Config::load(Some("english_18m_refl_2026-10"), None)?;
        config.weights_path = Some(weights.to_string_lossy().into_owned());
        config.weights_path_without_voice_cloning = None;
        config.flow_lm.weights_path = None;
        config.mimi.weights_path = None;
        config.flow_lm.lookup_table.tokenizer_path = tokenizer.to_string_lossy().into_owned();
        let model = TtsModel::<Q>::load(config,
            config::Origin::Custom(directory.to_string_lossy().into_owned()), &LoadOptions::default())?;
        unsafe { *out_handle = Box::into_raw(Box::new(Runtime { model, voices: VecDeque::new() })) };
        Ok(())
    })
}

#[unsafe(no_mangle)]
pub unsafe extern "C" fn local_pocket_destroy(handle: *mut Runtime) {
    if !handle.is_null() { let _ = catch_unwind(AssertUnwindSafe(|| unsafe { drop(Box::from_raw(handle)) })); }
}

impl Runtime {
    fn voice_index(&mut self, path: &str, maximum_seconds: f32) -> Result<usize> {
        if !maximum_seconds.is_finite() { bail!("invalid reference duration") }
        let metadata = std::fs::metadata(path)?;
        let key = format!("{path}|{maximum_seconds:.3}|{:?}|{}", metadata.modified(), metadata.len());
        if let Some(index) = self.voices.iter().position(|(k, _)| *k == key) {
            let item = self.voices.remove(index).unwrap();
            self.voices.push_back(item);
        } else {
            let voice = self.model.get_local_voice_bounded(path, maximum_seconds.clamp(1.0, 30.0))?;
            if self.voices.len() >= 16 { self.voices.pop_front(); }
            self.voices.push_back((key, voice));
        }
        Ok(self.voices.len() - 1)
    }
}

#[unsafe(no_mangle)]
pub unsafe extern "C" fn local_pocket_prewarm(handle: *mut Runtime, reference: *const c_char,
    max_reference_seconds: f32, error: *mut c_char, size: usize) -> i32 {
    guarded(error, size, || {
        let runtime = unsafe { handle.as_mut() }.ok_or_else(|| anyhow::anyhow!("null runtime"))?;
        runtime.voice_index(unsafe { string(reference)? }, max_reference_seconds)?;
        Ok(())
    })
}

pub type PcmCallback = unsafe extern "C" fn(*mut c_void, *const f32, u32, u32) -> i32;

/// Callback runs on the native decoder thread; its PCM is valid only during that call.
/// Return zero to cancel. Cancellation and duration failure never report success.
#[unsafe(no_mangle)]
pub unsafe extern "C" fn local_pocket_synthesize(handle: *mut Runtime, text: *const c_char,
    reference: *const c_char, max_reference_seconds: f32, maximum_seconds: f32, seed: i32,
    callback: Option<PcmCallback>, user: *mut c_void, error: *mut c_char, size: usize) -> i32 {
    guarded(error, size, || {
        let runtime = unsafe { handle.as_mut() }.ok_or_else(|| anyhow::anyhow!("null runtime"))?;
        let text = unsafe { string(text)? };
        if text.trim().is_empty() || text.len() > 16_384 { bail!("invalid or overlong speech input") }
        if !maximum_seconds.is_finite() { bail!("invalid audio duration ceiling") }
        let callback = callback.ok_or_else(|| anyhow::anyhow!("null PCM callback"))?;
        let index = runtime.voice_index(unsafe { string(reference)? }, max_reference_seconds)?;
        runtime.model.set_request_seed(seed)?;
        let stop = AtomicBool::new(false);
        let rate = runtime.model.sample_rate();
        let maximum = (maximum_seconds.clamp(1.0, 60.0) * rate as f32) as usize;
        let mut count = 0usize;
        // Raw user pointers aren't Send; transport its address, never dereference it in Rust.
        let address = user as usize;
        let mut on_chunk = |pcm: &[f32]| -> Result<()> {
            if count + pcm.len() > maximum {
                stop.store(true, Ordering::Relaxed);
                bail!("Pocket speech exceeded its audio safety budget")
            }
            if pcm.iter().any(|x| !x.is_finite()) { stop.store(true, Ordering::Relaxed); bail!("non-finite PCM") }
            if unsafe { callback(address as *mut c_void, pcm.as_ptr(), pcm.len() as u32, rate as u32) } == 0 {
                stop.store(true, Ordering::Relaxed);
                bail!("Speech synthesis was cancelled")
            }
            count += pcm.len();
            Ok(())
        };
        runtime.model.generate_audio_stream(&runtime.voices[index].1, text,
            defaults::MAX_TOKEN_PER_CHUNK, None, &stop, &mut on_chunk)?;
        if count == 0 { bail!("Pocket did not produce audio") }
        Ok(())
    })
}
