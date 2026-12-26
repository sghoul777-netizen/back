//! Tiny C interface to DeepFilterNet3 (model built in). Never panics across the boundary.
use df::tract::{DfParams, DfTract, ReduceMask, RuntimeParams};
use ndarray::{ArrayView2, ArrayViewMut2};
use std::panic::{catch_unwind, AssertUnwindSafe};
use std::ptr::null_mut;
use std::sync::{Mutex, Once};

struct Proto(Option<DfTract>);
// the model is only touched under the mutex, every user gets its own clone
unsafe impl Send for Proto {}

static PROTO: Mutex<Proto> = Mutex::new(Proto(None));
static LOAD: Once = Once::new();

fn load() -> Option<DfTract> {
    let params = RuntimeParams::default_with_ch(1)
        .with_thresholds(-15.0, 35.0, 35.0)
        .with_mask_reduce(ReduceMask::MEAN);
    DfTract::new(DfParams::default(), &params).ok()
}

/// Loads the model in the background; safe to call many times.
#[no_mangle]
pub extern "C" fn vfdf_prewarm() {
    LOAD.call_once(|| {
        std::thread::spawn(|| {
            let model = catch_unwind(load).ok().flatten();
            if let Ok(mut p) = PROTO.lock() {
                p.0 = model;
            }
        });
    });
}

/// A fresh denoiser, or null while the model is still loading. Never blocks.
#[no_mangle]
pub extern "C" fn vfdf_new() -> *mut DfTract {
    vfdf_prewarm();
    catch_unwind(|| match PROTO.try_lock() {
        Ok(p) => p.0.as_ref().map_or(null_mut(), |m| Box::into_raw(Box::new(m.clone()))),
        Err(_) => null_mut(),
    })
    .unwrap_or(null_mut())
}

/// # Safety
/// `m` comes from `vfdf_new`.
#[no_mangle]
pub unsafe extern "C" fn vfdf_set(m: *mut DfTract, atten_lim_db: f32, post_filter: f32) {
    let m = &mut *m;
    let _ = catch_unwind(AssertUnwindSafe(|| {
        m.set_atten_lim(atten_lim_db);
        m.set_pf_beta(post_filter);
    }));
}

/// Processes 480 samples (10 ms at 48 kHz) in [-1, 1]. Returns 0 on failure.
///
/// # Safety
/// `m` comes from `vfdf_new`, both buffers hold 480 floats.
#[no_mangle]
pub unsafe extern "C" fn vfdf_process(m: *mut DfTract, input: *const f32, output: *mut f32) -> i32 {
    let m = &mut *m;
    catch_unwind(AssertUnwindSafe(|| {
        let i = ArrayView2::from_shape_ptr((1, m.hop_size), input);
        let o = ArrayViewMut2::from_shape_ptr((1, m.hop_size), output);
        i32::from(m.process(i, o).is_ok())
    }))
    .unwrap_or(0)
}

/// # Safety
/// `m` comes from `vfdf_new` and is not used afterwards.
#[no_mangle]
pub unsafe extern "C" fn vfdf_free(m: *mut DfTract) {
    if !m.is_null() {
        drop(Box::from_raw(m));
    }
}
