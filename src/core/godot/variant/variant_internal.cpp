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
#include "core/godot/variant/variant_internal.h"

#include <godot_cpp/core/error_macros.hpp>
#include <godot_cpp/variant/variant.hpp>

bool GDE::VariantInternal::_layout_verified = false;
GDExtensionVariantGetInternalPtrFunc GDE::VariantInternal::_internal_getters[godot::Variant::VARIANT_MAX] = {};

void GDE::VariantInternal::initialize() {
    // NIL has no internal getter (the engine reports an error when asked for one), get_opaque_pointer() handles it.
    for (int i = 1; i < godot::Variant::VARIANT_MAX; i++) {
        _internal_getters[i] = GDE_INTERFACE(variant_get_ptr_internal_getter)(static_cast<GDExtensionVariantType>(i));
    }
    _layout_verified = _verify_layout();
}

bool GDE::VariantInternal::_verify_layout() {

    // An all-zero Variant must be NIL, and byte-identical to a default constructed one.
    alignas(godot::Variant) uint8_t zeroed[sizeof(godot::Variant)] = {};
    if (reinterpret_cast<godot::Variant*>(zeroed)->get_type() != godot::Variant::NIL) {
        #ifdef TOOLS_ENABLED
        WARN_PRINT("Orchestrator: an all-zero Variant isn't NIL in this engine, the script VM uses slower fallbacks.");
        #endif
        return false;
    }

    const godot::Variant nil;
    if (memcmp(nil._native_ptr(), zeroed, sizeof(zeroed)) != 0) {
        #ifdef TOOLS_ENABLED
        WARN_PRINT("Orchestrator: a NIL Variant isn't all zero in this engine, the script VM uses slower fallbacks.");
        #endif
        return false;
    }

    // The type must be the first 32 bits, for both inline and heap-stored values.
    const godot::Variant samples[] = {
        nil,
        godot::Variant(true),
        godot::Variant(int64_t(42)),
        godot::Variant(1.5),
        godot::Variant(godot::String("x")),
        godot::Variant(godot::Vector2(1, 2)),
        godot::Variant(godot::Transform3D()),
        godot::Variant(godot::StringName("x")),
        godot::Variant(static_cast<const godot::Object*>(nullptr)),
        godot::Variant(godot::Array()),
        godot::Variant(godot::Dictionary()),
        godot::Variant(godot::PackedByteArray()),
    };

    for (const godot::Variant& sample : samples) {
        uint32_t type;
        memcpy(&type, sample._native_ptr(), sizeof(type));
        if (type != static_cast<uint32_t>(sample.get_type())) {
            #ifdef TOOLS_ENABLED
            WARN_PRINT("Orchestrator: this engine doesn't store a Variant's type where expected, the script VM uses slower fallbacks.");
            #endif
            return false;
        }
    }

    return true;
}
