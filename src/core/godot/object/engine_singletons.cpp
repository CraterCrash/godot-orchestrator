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
#include "core/godot/object/engine_singletons.h"

#include "core/godot/gdextension_compat.h"

#include <godot_cpp/classes/engine.hpp>
#include <godot_cpp/templates/local_vector.hpp>

namespace GDE {
    // Tracked by instance id rather than pointer, as some singletons are destroyed before the library unloads.
    static LocalVector<uint64_t> tracked_singleton_ids;

    Object* EngineSingletons::get(const StringName& p_name) {
        Object* singleton = Engine::get_singleton()->get_singleton(p_name);
        if (singleton) {
            const uint64_t id = singleton->get_instance_id();
            if (!tracked_singleton_ids.has(id)) {
                tracked_singleton_ids.push_back(id);
            }
        }
        return singleton;
    }

    void EngineSingletons::release_bindings() {
        for (const uint64_t id : tracked_singleton_ids) {
            // Resolved through the raw interface so that no binding is recreated in the process.
            GDExtensionObjectPtr object = GDE_INTERFACE(object_get_instance_from_id)(id);
            if (object) {
                GDE_INTERFACE(object_free_instance_binding)(object, GDE_INTERFACE(token));
            }
        }
        tracked_singleton_ids.clear();
    }
}
