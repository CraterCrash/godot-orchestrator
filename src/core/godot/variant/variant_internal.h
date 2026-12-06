// This file is part of the Godot Orchestrator project.
//
// Copyright (c) 2023-present Crater Crash Studios LLC and its contributors.
//
// Licensed under the Apache License, Version 2.0 (the "License");
// you may not use this file except in compliance with the License.
// You may obtain a copy of the License at
//
//		http://www.apache.org/licenses/LICENSE-2.0
//
// Unless required by applicable law or agreed to in writing, software
// distributed under the License is distributed on an "AS IS" BASIS,
// WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
// See the License for the specific language governing permissions and
// limitations under the License.
//
#pragma once

#include "core/godot/gdextension_compat.h"

#include <godot_cpp/variant/variant.hpp>

#include <cstring>

namespace GDE {
    /// Direct access to a Variant's storage. Everything here that reads the engine's Variant layout is checked once
    /// by initialize() and falls back to the GDExtension interface if that check failed.
    struct VariantInternal {
    private:
        static bool _layout_verified;

        // The engine's internal getters, the same functions godot-cpp's VariantInternal uses but keeps private.
        static GDExtensionVariantGetInternalPtrFunc _internal_getters[godot::Variant::VARIANT_MAX];

        // Mirrors the engine's Variant::needs_deinit (core/variant/variant.h): whether destroying a Variant of the
        // type does anything. Sized by its initializer so a new Variant type fails the static_assert below.
        static constexpr bool NEEDS_DEINIT[] = {
            false, // NIL
            false, // BOOL
            false, // INT
            false, // FLOAT
            true,  // STRING
            false, // VECTOR2
            false, // VECTOR2I
            false, // RECT2
            false, // RECT2I
            false, // VECTOR3
            false, // VECTOR3I
            true,  // TRANSFORM2D
            false, // VECTOR4
            false, // VECTOR4I
            false, // PLANE
            false, // QUATERNION
            true,  // AABB
            true,  // BASIS
            true,  // TRANSFORM3D
            true,  // PROJECTION
            false, // COLOR
            true,  // STRING_NAME
            true,  // NODE_PATH
            false, // RID
            true,  // OBJECT
            true,  // CALLABLE
            true,  // SIGNAL
            true,  // DICTIONARY
            true,  // ARRAY
            true,  // PACKED_BYTE_ARRAY
            true,  // PACKED_INT32_ARRAY
            true,  // PACKED_INT64_ARRAY
            true,  // PACKED_FLOAT32_ARRAY
            true,  // PACKED_FLOAT64_ARRAY
            true,  // PACKED_STRING_ARRAY
            true,  // PACKED_VECTOR2_ARRAY
            true,  // PACKED_VECTOR3_ARRAY
            true,  // PACKED_COLOR_ARRAY
            true,  // PACKED_VECTOR4_ARRAY
        };
        static_assert(sizeof(NEEDS_DEINIT) == godot::Variant::VARIANT_MAX, "NEEDS_DEINIT must have an entry for every Variant type.");

        static bool _verify_layout();

    public:
        VariantInternal() = delete;

        /// Caches the engine's internal getters and checks the parts of the engine's Variant layout that the fast
        /// paths below and the VM rely on:
        ///  - an all-zero Variant is a NIL Variant (the VM zeroes its stack instead of constructing each slot);
        ///  - a Variant's type is stored as a 32-bit value at the start of the Variant.
        /// Called once at startup, before any script runs.
        static void initialize();

        /// Whether initialize() confirmed the layout. When false, callers must not rely on it.
        _FORCE_INLINE_ static bool is_layout_verified() { return _layout_verified; }

        /// Makes the Variant a default value of the type, releasing its old value first like the engine's
        /// VariantInternal::initialize. variant_construct writes into uninitialized memory, so without that a value
        /// still held by the Variant (e.g. a String or a reference) would leak.
        _FORCE_INLINE_ static void initialize(godot::Variant* p_value, godot::Variant::Type p_type) {
            destroy(p_value);
            GDExtensionCallError error;
            GDE_INTERFACE(variant_construct)(
                static_cast<GDExtensionVariantType>(p_type),
                p_value,
                nullptr,
                0,
                &error);
        }

        /// The Variant's type, read from its storage rather than through Variant::get_type(), which calls into the
        /// engine.
        _FORCE_INLINE_ static godot::Variant::Type get_type(const godot::Variant* p_value) {
            if (likely(_layout_verified)) {
                uint32_t type;
                memcpy(&type, p_value->_native_ptr(), sizeof(type));
                return static_cast<godot::Variant::Type>(type);
            }
            return p_value->get_type();
        }

        /// A pointer to the Variant's value, like godot-cpp's VariantInternal::get_opaque_pointer but with one call
        /// into the engine instead of two (that one also asks the engine for the type).
        _FORCE_INLINE_ static void* get_opaque_pointer(godot::Variant* p_value) {
            const godot::Variant::Type type = get_type(p_value);
            return type == godot::Variant::NIL ? nullptr : _internal_getters[type](p_value);
        }

        _FORCE_INLINE_ static const void* get_opaque_pointer(const godot::Variant* p_value) {
            return get_opaque_pointer(const_cast<godot::Variant*>(p_value));
        }

        /// Whether destroying a Variant of the type does anything (strings, containers, objects, heap-stored math types).
        _FORCE_INLINE_ static bool needs_deinit(godot::Variant::Type p_type) {
            return p_type < 0 || p_type >= godot::Variant::VARIANT_MAX || NEEDS_DEINIT[p_type];
        }

        /// Destroys the Variant in place. ~Variant() always calls into the engine, so this skips it for the types the
        /// engine doesn't need to destroy (e.g. NIL, INT, FLOAT), where it would do nothing.
        _FORCE_INLINE_ static void destroy(godot::Variant* p_value) {
            if (likely(_layout_verified)) {
                const godot::Variant::Type type = get_type(p_value);
                if (type >= 0 && type < godot::Variant::VARIANT_MAX && !NEEDS_DEINIT[type]) {
                    return;
                }
            }
            p_value->~Variant();
        }

        /// Same as <code>*p_value = Variant()</code>, which in godot-cpp constructs a NIL and destroys the old value through
        /// the engine. The old value is released, then the Variant is zeroed, which is NIL in the verified layout.
        _FORCE_INLINE_ static void clear(godot::Variant* p_value) {
            if (likely(_layout_verified)) {
                destroy(p_value);
                memset(p_value->_native_ptr(), 0, sizeof(godot::Variant));
                return;
            }
            *p_value = godot::Variant();
        }

        /// Same as <code>*p_dst = *p_src</code>, which in godot-cpp is three calls into the engine. When neither value
        /// has anything to destroy or reference count, the engine's copy is the value bytes, so they're copied directly.
        _FORCE_INLINE_ static void assign(godot::Variant* p_dst, const godot::Variant* p_src) {
            if (likely(_layout_verified)) {
                const uint32_t dst_type = static_cast<uint32_t>(get_type(p_dst));
                const uint32_t src_type = static_cast<uint32_t>(get_type(p_src));
                if (dst_type < godot::Variant::VARIANT_MAX && src_type < godot::Variant::VARIANT_MAX
                        && !NEEDS_DEINIT[dst_type] && !NEEDS_DEINIT[src_type]) {
                    // A fixed-size memcpy compiles to a few moves (GCC calls memmove instead). Assigning such a value to
                    // itself changes nothing, so the same Variant is skipped rather than copied over itself.
                    if (likely(p_dst != p_src)) {
                        memcpy(p_dst->_native_ptr(), p_src->_native_ptr(), sizeof(godot::Variant));
                    }
                    return;
                }
            }
            *p_dst = *p_src;
        }
    };
}
