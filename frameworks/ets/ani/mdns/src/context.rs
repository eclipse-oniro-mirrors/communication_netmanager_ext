// Copyright (c) 2026 Huawei Device Co., Ltd.
// Licensed under the Apache License, Version 2.0 (the "License");
// you may not use this file except in compliance with the License.
// You may obtain a copy of the License at
//
//     http://www.apache.org/licenses/LICENSE-2.0
//
// Unless required by applicable law or agreed to in writing, software
// distributed under the License is distributed on an "AS IS" BASIS,
// WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
// See the License for the specific language governing permissions and
// limitations under the License.

//! Application context utilities and wrapper.
//!
//! This module provides utilities for accessing application context information
//! and file system paths. It wraps the underlying native context implementation
//! and provides a safe Rust API.

use ani_rs::objects::AniObject;
use ani_rs::AniEnv;
use cxx::SharedPtr;

use crate::wrapper;

/// Determines whether the provided environment and object represent a stage context.
///
/// # Arguments
///
/// * `env` - The animation environment
/// * `ani_object` - The animation object
///
/// # Safety
///
/// This function performs pointer casting and calls an unsafe C function.
/// The caller must ensure that the provided environment and object are valid
/// and properly initialized.
#[inline]
pub fn is_stage_context(env: &AniEnv, ani_object: &AniObject) -> bool {
    // Cast to the appropriate types required by the C++ function
    let raw_env = env.inner as *mut wrapper::AniEnv;
    let raw_object = ani_object.as_raw() as *mut wrapper::AniObject;
    unsafe { wrapper::ffi::IsStageContext(raw_env, raw_object) }
}

pub struct Context {
    /// Inner C++ context shared pointer
    pub inner: SharedPtr<wrapper::ffi::Context>,
}

impl Context {
    /// Creates a new Context from animation environment and object.
    ///
    /// # Arguments
    ///
    /// * `env` - The animation environment
    /// * `ani_object` - The animation object
    ///
    /// # Safety
    ///
    /// This function performs pointer casting and calls an unsafe C function.
    /// The caller must ensure that the provided environment and object are valid
    /// and properly initialized.
    pub fn new(env: &AniEnv, ani_object: &AniObject) -> Option<Self> {
        if !is_stage_context(env, ani_object) {
            return None;
        }
        let raw_env = env.inner as *mut wrapper::AniEnv;
        let raw_object = ani_object.as_raw() as *mut wrapper::AniObject;
        let inner = unsafe { wrapper::ffi::GetStageModeContext(raw_env, raw_object) };
        if inner.is_null() {
            return None;
        }
        Some(Self { inner })
    }

    /// Retrieves the bundle name associated with this context.
    pub fn get_bundle_name(&self) -> Option<String> {
        if self.inner.is_null() {
            return None;
        }
        Some(wrapper::ffi::GetBundleName(self.inner.clone()))
    }
}

