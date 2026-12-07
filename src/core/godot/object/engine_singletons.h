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

#include <godot_cpp/core/object.hpp>

using namespace godot;

namespace GDE {
    /// Resolves engine singletons by name while taking responsibility for the instance bindings that creates.
    ///
    /// godot-cpp only releases the bindings of singletons obtained through the generated, class-specific
    /// <code>T::get_singleton()</code> accessors. A binding created by <code>Engine::get_singleton(name)</code>
    /// stays attached to the engine object, and when that object outlives this library, the engine calls the
    /// binding's free callback in unloaded code, crashing on exit (godotengine/godot-cpp#1900).
    struct EngineSingletons {
        /// Returns the named engine singleton, tracking it so its binding is released on shutdown.
        static Object* get(const StringName& p_name);

        /// Releases the bindings of all tracked singletons that are still alive.
        /// Must be called after the last use of any engine singleton, before the library is unloaded.
        static void release_bindings();
    };
}
