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
#include "core/godot/variant/variant.h"

#include "api/extension_db.h"
#include "common/dictionary_utils.h"
#include "common/method_utils.h"
#include "common/resource_utils.h"
#include "common/string_utils.h"
#include "core/godot/gdextension_compat.h"
#include "core/godot/variant/variant_internal.h"
#include "orchestration/serialization/text/variant_parser.h"

#include <godot_cpp/classes/expression.hpp>
#include <godot_cpp/core/object.hpp>
#include <godot_cpp/variant/variant_internal.hpp>

template <typename T> T cast_to(const Variant& p_value) {
    return T(p_value);
}

template <typename L, typename R>
        constexpr int64_t str_compare(const L *l_ptr, const R *r_ptr) {
    while (true) {
        const char32_t l = *l_ptr;
        const char32_t r = *r_ptr;

        if (l == 0 || l != r) {
            return static_cast<int64_t>(l) - static_cast<int64_t>(r);
        }

        l_ptr++;
        r_ptr++;
    }
}

struct AlphCompare {
    template <typename LT, typename RT>
    _FORCE_INLINE_ bool operator()(const LT &l, const RT &r) const {
        return compare(l, r);
    }
    _FORCE_INLINE_ static bool compare(const StringName &l, const StringName &r) {
        const String lhs = l;
        const String rhs = r;
        return str_compare(lhs.utf8().get_data(), rhs.utf8().get_data()) < 0;
    }
    _FORCE_INLINE_ static bool compare(const String &l, const StringName &r) {
        const String rhs = r;
        return str_compare(l.utf8().get_data(), rhs.utf8().get_data()) < 0;
    }
    _FORCE_INLINE_ static bool compare(const StringName &l, const String &r) {
        const String lhs = l;
        return str_compare(lhs.utf8().get_data(), r.utf8().get_data()) < 0;
    }
    _FORCE_INLINE_ static bool compare(const String &l, const String &r) {
        return str_compare(l.utf8().get_data(), r.utf8().get_data()) < 0;
    }
};

bool GDE::Variant::StringLikeVariantOrder::compare(const godot::Variant &p_lhs, const godot::Variant &p_rhs) {
    if (p_lhs.get_type() == godot::Variant::STRING) {
        const String& lhs = *godot::VariantInternal::get_string(&p_lhs);
        if (p_rhs.get_type() == godot::Variant::STRING) {
            return AlphCompare::compare(lhs, *godot::VariantInternal::get_string(&p_rhs));
        } else if (p_rhs.get_type() == godot::Variant::STRING_NAME) {
            return AlphCompare::compare(lhs, *godot::VariantInternal::get_string_name(&p_rhs));
        }
    } else if (p_lhs.get_type() == godot::Variant::STRING_NAME) {
        const StringName& lhs = *godot::VariantInternal::get_string_name(&p_lhs);
        if (p_rhs.get_type() == godot::Variant::STRING) {
            return AlphCompare::compare(lhs, *godot::VariantInternal::get_string(&p_rhs));
        } else if (p_rhs.get_type() == godot::Variant::STRING_NAME) {
            return AlphCompare::compare(lhs, *godot::VariantInternal::get_string_name(&p_rhs));
        }
    }

    return p_lhs < p_rhs;
}

bool GDE::Variant::StringLikeVariantComparator::compare(const godot::Variant& p_lhs, const godot::Variant& p_rhs) {
    if (p_lhs.hash_compare(p_rhs)) {
        return true;
    }
    if (p_lhs.get_type() == godot::Variant::STRING && p_rhs.get_type() == godot::Variant::STRING_NAME) {
        return *godot::VariantInternal::get_string(&p_lhs) == *godot::VariantInternal::get_string_name(&p_rhs);
    }
    if (p_lhs.get_type() == godot::Variant::STRING_NAME && p_rhs.get_type() == godot::Variant::STRING) {
        return *godot::VariantInternal::get_string_name(&p_lhs) == *godot::VariantInternal::get_string(&p_rhs);
    }
    return false;
}

bool GDE::Variant::is_null(const godot::Variant& p_value) {
    if (p_value.get_type() == godot::Variant::OBJECT) {
        if (cast_to<Object*>(p_value)) {
            return false;
        }
    }
    return true;
}

bool GDE::Variant::is_read_only(const godot::Variant& p_value) {
    switch (p_value.get_type()) {
        case godot::Variant::ARRAY:
            return godot::VariantInternal::get_array(&p_value)->is_read_only();
        case godot::Variant::DICTIONARY:
            return godot::VariantInternal::get_dictionary(&p_value)->is_read_only();
        default:
            return false;
    }
}

bool GDE::Variant::is_ref_counted(const godot::Variant& p_value) {
    if (p_value.get_type() == godot::Variant::OBJECT) {
        Object* object = cast_to<Object*>(p_value);
        return ObjectID(object->get_instance_id()).is_ref_counted();
    }
    return false;
}

bool GDE::Variant::is_type_shared(Type p_type) {
    // take from variant.cpp
    switch (p_type) {
        case godot::Variant::OBJECT:
        case godot::Variant::ARRAY:
        case godot::Variant::DICTIONARY:
        // NOTE: Packed array constructors **do** copies (unlike `Array()` and `Dictionary()`),
        // whereas they pass by reference when inside a `Variant`.
        case godot::Variant::PACKED_BYTE_ARRAY:
        case godot::Variant::PACKED_INT32_ARRAY:
        case godot::Variant::PACKED_INT64_ARRAY:
        case godot::Variant::PACKED_FLOAT32_ARRAY:
        case godot::Variant::PACKED_FLOAT64_ARRAY:
        case godot::Variant::PACKED_STRING_ARRAY:
        case godot::Variant::PACKED_VECTOR2_ARRAY:
        case godot::Variant::PACKED_VECTOR3_ARRAY:
        case godot::Variant::PACKED_COLOR_ARRAY:
        case godot::Variant::PACKED_VECTOR4_ARRAY:
            return true;
        default:
            return false;
    }
}

bool GDE::Variant::is_shared(const godot::Variant& p_value) {
    return is_type_shared(p_value.get_type());
}

Variant GDE::Variant::evaluate(godot::Variant::Operator p_operator, const godot::Variant& p_left, const godot::Variant& p_right, bool& r_valid) {
    r_valid = false;
    godot::Variant result;
    godot::Variant::evaluate(p_operator, p_left, p_right, result, r_valid);
    return result;
}

Variant GDE::Variant::evaluate(godot::Variant::Operator p_operator, const godot::Variant& p_left, const godot::Variant& p_right) {
    bool r_valid = false;
    return evaluate(p_operator, p_left, p_right, r_valid);
}

StringName GDE::Variant::get_operator_name(godot::Variant::Operator p_operator) {
    static const char *_op_names[godot::Variant::OP_MAX] = {
        "==",
        "!=",
        "<",
        "<=",
        ">",
        ">=",
        "+",
        "-",
        "*",
        "/",
        "unary-",
        "unary+",
        "%",
        "**",
        "<<",
        ">>",
        "&",
        "|",
        "^",
        "~",
        "and",
        "or",
        "xor",
        "not",
        "in"
    };

    ERR_FAIL_INDEX_V(p_operator, godot::Variant::OP_MAX, "");
    return _op_names[p_operator];
}

GDE::Variant::Type GDE::Variant::get_operator_return_type(godot::Variant::Operator p_operator, Type p_left, Type p_right) {
    ERR_FAIL_INDEX_V(p_operator, godot::Variant::OP_MAX, godot::Variant::NIL);
    ERR_FAIL_INDEX_V(p_left, godot::Variant::VARIANT_MAX, godot::Variant::NIL);

    // Comparison and logical operators always yield a boolean, regardless of operand types.
    // ExtensionDB only catalogs the builtin math/container types, so operand types it doesn't
    // track (notably OBJECT and NIL) have no operator rows to scan; short-circuit them.
    // Mirrors OScriptNodePromotableOperator::_get_result_type().
    switch (p_operator) {
        case godot::Variant::OP_EQUAL:
        case godot::Variant::OP_NOT_EQUAL:
        case godot::Variant::OP_LESS:
        case godot::Variant::OP_LESS_EQUAL:
        case godot::Variant::OP_GREATER:
        case godot::Variant::OP_GREATER_EQUAL:
        case godot::Variant::OP_AND:
        case godot::Variant::OP_OR:
        case godot::Variant::OP_XOR:
        case godot::Variant::OP_NOT:
        case godot::Variant::OP_IN:
            return godot::Variant::BOOL;
        default:
            break;
    }

    const BuiltInType built_in_type = ExtensionDB::get_builtin_type(p_left);
    for (const OperatorInfo& info : built_in_type.operators) {
        if (info.left_type == p_left && info.right_type == p_right && VariantOperators::to_engine(info.op) == p_operator) {
            return info.return_type;
        }
    }

    return godot::Variant::NIL;
}

GDExtensionPtrOperatorEvaluator GDE::Variant::get_validated_operator_evaluator(godot::Variant::Operator p_operator, Type p_left, Type p_right) {
    GDExtensionVariantOperator op;
    switch (p_operator) {
        case godot::Variant::Operator::OP_EQUAL:
            op = GDEXTENSION_VARIANT_OP_EQUAL;
            break;
        case godot::Variant::Operator::OP_NOT_EQUAL:
            op = GDEXTENSION_VARIANT_OP_NOT_EQUAL;
            break;
        case godot::Variant::Operator::OP_LESS:
            op = GDEXTENSION_VARIANT_OP_LESS;
            break;
        case godot::Variant::Operator::OP_LESS_EQUAL:
            op = GDEXTENSION_VARIANT_OP_LESS_EQUAL;
            break;
        case godot::Variant::Operator::OP_GREATER:
            op = GDEXTENSION_VARIANT_OP_GREATER;
            break;
        case godot::Variant::Operator::OP_GREATER_EQUAL:
            op = GDEXTENSION_VARIANT_OP_GREATER_EQUAL;
            break;
        case godot::Variant::Operator::OP_ADD:
            op = GDEXTENSION_VARIANT_OP_ADD;
            break;
        case godot::Variant::Operator::OP_SUBTRACT:
            op = GDEXTENSION_VARIANT_OP_SUBTRACT;
            break;
        case godot::Variant::Operator::OP_MULTIPLY:
            op = GDEXTENSION_VARIANT_OP_MULTIPLY;
            break;
        case godot::Variant::Operator::OP_DIVIDE:
            op = GDEXTENSION_VARIANT_OP_DIVIDE;
            break;
        case godot::Variant::Operator::OP_NEGATE:
            op = GDEXTENSION_VARIANT_OP_NEGATE;
            break;
        case godot::Variant::Operator::OP_POSITIVE:
            op = GDEXTENSION_VARIANT_OP_POSITIVE;
            break;
        case godot::Variant::Operator::OP_MODULE:
            op = GDEXTENSION_VARIANT_OP_MODULE;
            break;
        case godot::Variant::Operator::OP_POWER:
            op = GDEXTENSION_VARIANT_OP_POWER;
            break;
        case godot::Variant::Operator::OP_SHIFT_LEFT:
            op = GDEXTENSION_VARIANT_OP_SHIFT_LEFT;
            break;
        case godot::Variant::Operator::OP_SHIFT_RIGHT:
            op = GDEXTENSION_VARIANT_OP_SHIFT_RIGHT;
            break;
        case godot::Variant::Operator::OP_BIT_AND:
            op = GDEXTENSION_VARIANT_OP_BIT_AND;
            break;
        case godot::Variant::Operator::OP_BIT_OR:
            op = GDEXTENSION_VARIANT_OP_BIT_OR;
            break;
        case godot::Variant::Operator::OP_BIT_XOR:
            op = GDEXTENSION_VARIANT_OP_BIT_XOR;
            break;
        case godot::Variant::Operator::OP_BIT_NEGATE:
            op = GDEXTENSION_VARIANT_OP_BIT_NEGATE;
            break;
        case godot::Variant::Operator::OP_AND:
            op = GDEXTENSION_VARIANT_OP_AND;
            break;
        case godot::Variant::Operator::OP_OR:
            op = GDEXTENSION_VARIANT_OP_OR;
            break;
        case godot::Variant::Operator::OP_XOR:
            op = GDEXTENSION_VARIANT_OP_XOR;
            break;
        case godot::Variant::Operator::OP_NOT:
            op = GDEXTENSION_VARIANT_OP_NOT;
            break;
        case godot::Variant::Operator::OP_IN:
            op = GDEXTENSION_VARIANT_OP_IN;
            break;
        case godot::Variant::Operator::OP_MAX:
            op = GDEXTENSION_VARIANT_OP_MAX;
            break;
        default:
            ERR_FAIL_V_MSG(nullptr, "Failed to map Variant operator: " + itos(p_operator));
    }

    return GDE_INTERFACE(variant_get_ptr_operator_evaluator)(
        op,
        static_cast<GDExtensionVariantType>(p_left),
        static_cast<GDExtensionVariantType>(p_right));
}

GDExtensionCallError GDE::Variant::construct(Type p_type, godot::Variant& r_value, ConstVariantPtrs p_args, int p_arg_count) {
    // The `variant_construct` API expects an uninitialized value
    // To adhere to that requirement, this resets the variant to uninitialized before the call.
    r_value.clear();

    GDExtensionCallError error;
    GDE_INTERFACE(variant_construct)(
        static_cast<GDExtensionVariantType>(p_type),
        &r_value,
        reinterpret_cast<const GDExtensionConstVariantPtr*>(p_args),
        p_arg_count,
        &error);
    return error;
}

void GDE::Variant::construct(Type p_type, godot::Variant& r_value, ConstVariantPtrs p_args, int p_arg_count, GDExtensionCallError& r_error) {
    r_error = construct(p_type, r_value, p_args, p_arg_count);
}

Vector<MethodInfo> GDE::Variant::get_constructor_list(Type p_type) {
    ERR_FAIL_INDEX_V(p_type, godot::Variant::VARIANT_MAX, {});

    Vector<MethodInfo> constructors;
    const BuiltInType type = ExtensionDB::get_builtin_type(p_type);
    for (const ConstructorInfo& info : type.constructors) {
        MethodInfo method;
        method.return_val.type = p_type;
        method.name = godot::Variant::get_type_name(p_type);
        for (const PropertyInfo& argument : info.arguments) {
            method.arguments.push_back(argument);
        }
        constructors.push_back(method);
    }

    return constructors;
}

Vector<MethodInfo> GDE::Variant::get_method_list(const godot::Variant& p_value) {
    if (p_value.get_type() == godot::Variant::OBJECT) {
        Object *object = p_value.get_validated_object();
        if (object) {
            Vector<MethodInfo> methods;
            const TypedArray<Dictionary> method_list = object->get_method_list();
            for (uint32_t i = 0; i < method_list.size(); i++) {
                methods.push_back(DictionaryUtils::to_method(method_list[i]));
            }
            return methods;
        }
        return {};
    }

    return ExtensionDB::get_builtin_type(p_value.get_type()).get_method_list();
}

Vector<PropertyInfo> GDE::Variant::get_property_list(const godot::Variant& p_value) {
    if (p_value.get_type() == godot::Variant::DICTIONARY) {
        Vector<PropertyInfo> properties;
        const Dictionary& dict = p_value;
        const Array keys = dict.keys();
        for (uint32_t i = 0; i < keys.size(); i++) {
            const godot::Variant& key = keys[i];
            if (key.get_type() == godot::Variant::STRING){
                properties.push_back(PropertyInfo(dict.get(key, godot::Variant()).get_type(), key));
            }
        }
        return properties;
    } else if (p_value.get_type() == godot::Variant::OBJECT) {
        Vector<PropertyInfo> properties;
        Object* object = p_value.get_validated_object();
        ERR_FAIL_NULL_V(object, properties);

        const TypedArray<Dictionary> property_list = object->get_property_list();
        for (uint32_t i = 0; i < property_list.size(); i++) {
            properties.push_back(DictionaryUtils::to_property(property_list[i]));
        }
        return properties;
    }

    return ExtensionDB::get_builtin_type(p_value.get_type()).properties;
}

GDE::Variant::Type GDE::Variant::get_member_type(Type p_type, const StringName& p_name) {
    BuiltInType built_in_type = ExtensionDB::get_builtin_type(p_type);
    for (const PropertyInfo& property : built_in_type.properties) {
        if (property.name == p_name) {
            return property.type;
        }
    }
    ERR_FAIL_V_MSG(godot::Variant::NIL, "Failed to resolve member type for " + p_name);
}

GDExtensionPtrSetter GDE::Variant::get_member_validated_setter(Type p_type, const StringName& p_name) {
    return GDE_INTERFACE(variant_get_ptr_setter)(static_cast<GDExtensionVariantType>(p_type), &p_name);
}

GDExtensionPtrGetter GDE::Variant::get_member_validated_getter(Type p_type, const StringName& p_name) {
    return GDE_INTERFACE(variant_get_ptr_getter)(static_cast<GDExtensionVariantType>(p_type), &p_name);
}

GDExtensionPtrIndexedSetter GDE::Variant::get_member_validated_indexed_setter(Type p_type) {
    return GDE_INTERFACE(variant_get_ptr_indexed_setter)(static_cast<GDExtensionVariantType>(p_type));
}

GDExtensionPtrIndexedGetter GDE::Variant::get_member_validated_indexed_getter(Type p_type) {
    return GDE_INTERFACE(variant_get_ptr_indexed_getter)(static_cast<GDExtensionVariantType>(p_type));
}

GDExtensionPtrKeyedSetter GDE::Variant::get_member_validated_keyed_setter(Type p_type) {
    return GDE_INTERFACE(variant_get_ptr_keyed_setter)(static_cast<GDExtensionVariantType>(p_type));
}

GDExtensionPtrKeyedGetter GDE::Variant::get_member_validated_keyed_getter(Type p_type) {
    return GDE_INTERFACE(variant_get_ptr_keyed_getter)(static_cast<GDExtensionVariantType>(p_type));
}

bool GDE::Variant::has_constant(Type p_type, const StringName& p_value) {
    ERR_FAIL_INDEX_V(p_type, godot::Variant::VARIANT_MAX, false);

    const BuiltInType type = ExtensionDB::get_builtin_type(p_type);
    for (const ConstantInfo& ci : type.constants) {
        if (ci.name == p_value) {
            return true;
        }
    }
    return false;
}

Variant GDE::Variant::get_constant_value(Type p_type, const StringName& p_constant_name, bool* r_valid) {
    if (r_valid) {
        *r_valid = false;
    }

    ERR_FAIL_INDEX_V(p_type, godot::Variant::VARIANT_MAX, 0);

    const BuiltInType type = ExtensionDB::get_builtin_type(p_type);
    for (const ConstantInfo& ci : type.constants) {
        if (ci.name == p_constant_name) {
            if (r_valid) {
                *r_valid = true;
            }
            return ci.value;
        }
    }

    return -1;
}

bool GDE::Variant::has_enum(Type p_type, const StringName& p_enum_name) {
    ERR_FAIL_INDEX_V(p_type, godot::Variant::VARIANT_MAX, false);

    const BuiltInType type = ExtensionDB::get_builtin_type(p_type);
    for (const EnumInfo& ei : type.enums) {
        if (ei.name == p_enum_name) {
            return true;
        }
    }
    return false;
}

int GDE::Variant::get_enum_value(Type p_type, const StringName& p_enum_name, const StringName& p_enumeration, bool* r_valid) {
    if (r_valid) {
        *r_valid = false;
    }

    ERR_FAIL_INDEX_V(p_type, godot::Variant::VARIANT_MAX, -1);

    const BuiltInType type = ExtensionDB::get_builtin_type(p_type);
    for (const EnumInfo& ei : type.enums) {
        if (ei.name == p_enum_name) {
            for (const EnumValue& value : ei.values) {
                if (value.name == p_enumeration) {
                    if (r_valid) {
                        *r_valid = true;
                    }
                    return value.value;
                }
            }
        }
    }

    return -1;
}

Vector<StringName> GDE::Variant::get_enumerations_for_enum(Type p_type, const StringName& p_enum_name) {
    ERR_FAIL_INDEX_V(p_type, godot::Variant::VARIANT_MAX, {});

    Vector<StringName> results;
    const BuiltInType type = ExtensionDB::get_builtin_type(p_type);
    for (const EnumInfo& ei : type.enums) {
        if (ei.name == p_enum_name) {
            for (const EnumValue& value : ei.values) {
                results.push_back(value.name);
            }
        }
    }
    return results;
}

StringName GDE::Variant::get_enum_for_enumeration(Type p_type, const StringName& p_enumeration) {
    ERR_FAIL_INDEX_V(p_type, godot::Variant::VARIANT_MAX, {});

    const BuiltInType type = ExtensionDB::get_builtin_type(p_type);
    for (const EnumInfo& ei : type.enums) {
        for (const EnumValue& value : ei.values) {
            if (value.name == p_enumeration) {
                return ei.name;
            }
        }
    }

    return {};
}

bool GDE::Variant::has_builtin_method(Type p_type, const StringName& p_name) {
    return ExtensionDB::get_builtin_type(p_type).methods.has(p_name);
}

bool GDE::Variant::has_builtin_method_return_value(Type p_type, const StringName& p_name) {
    const BuiltInType built_in_type = ExtensionDB::get_builtin_type(p_type);
    for (const MethodInfo& method : built_in_type.get_method_list()) {
        if (method.name == p_name) {
            return MethodUtils::has_return_value(method);
        }
    }
    return false;
}

MethodInfo GDE::Variant::get_builtin_method_info(Type p_type, const StringName& p_name) {
    const BuiltInType built_in_type = ExtensionDB::get_builtin_type(p_type);
    for (const MethodInfo& mi : built_in_type.get_method_list()) {
        if (mi.name == p_name) {
            return mi;
        }
    }
    return {};
}

MethodInfo GDE::Variant::get_builtin_method(Type p_type, const StringName& p_name) {
    return get_builtin_method_info(p_type, p_name);
}

int64_t GDE::Variant::get_builtin_method_hash(Type p_type, const StringName& p_name) {
    const BuiltInType built_in_type = ExtensionDB::get_builtin_type(p_type);
    if (built_in_type.methods.has(p_name)) {
        return built_in_type.methods[p_name].hash;
    }
    return 0;
}

bool GDE::Variant::has_utility_function(const StringName& p_function) {
    return ExtensionDB::is_utility_function(p_function);
}

bool GDE::Variant::has_utility_function_return_value(const StringName& p_function) {
    if (has_utility_function(p_function)) {
        return MethodUtils::has_return_value(ExtensionDB::get_utility_function(p_function).method.return_val);
    }
    return false;
}

// Calls a utility function by evaluating it as an Expression. This is slow, and is only used as a fallback when the
// function pointer can't be used, or to recover the error for a vararg call that failed.
static bool _call_utility_function_expression(const StringName& p_function, godot::Variant& r_value, GDE::Variant::ConstVariantPtrs p_args, int p_arg_count, GDExtensionCallError& r_error, String& r_reason) {
    Array args;
    PackedStringArray arg_names;
    for (int i = 0; i < p_arg_count; i++) {
        arg_names.push_back(vformat("x%d", i));
        args.push_back(*p_args[i]);
    }

    r_error.argument = 0;
    r_error.expected = 0;
    r_error.error = GDEXTENSION_CALL_OK;

    const String expression = vformat("%s(%s)", p_function, StringUtils::join(",", arg_names));
    Ref<Expression> parser;
    parser.instantiate();

    Error err = parser->parse(expression, arg_names);
    if (err != OK) {
        r_error.error = GDEXTENSION_CALL_ERROR_INVALID_ARGUMENT;
        r_reason = vformat(R"*(Error calling utility function "%s()": %s)*", p_function, parser->get_error_text());
        return false;
    }

    godot::Variant result = parser->execute(args, nullptr, false);
    if (parser->has_execute_failed()) {
        r_error.error = GDEXTENSION_CALL_ERROR_INVALID_ARGUMENT;
        r_reason = vformat(R"*(Error executing utility function "%s()": %s)*", p_function, parser->get_error_text());
        if (result.get_type() == godot::Variant::STRING) {
            r_value = result;
        }
        return false;
    }

    r_error.error = GDEXTENSION_CALL_OK;
    r_value = result;
    return true;
}

// Variant-returning utility functions return null or an error message String when the call fails.
static bool _is_utility_function_failure_value(const godot::Variant& p_value) {
    const godot::Variant::Type type = p_value.get_type();
    return type == godot::Variant::NIL || type == godot::Variant::STRING;
}

// Makes the pointer call, passing a return pointer that matches how the function encodes its return value: a Variant*
// for Variant returns, an Object** for Object returns, otherwise a pointer to the raw value of the return type.
static void _call_utility_function_ptr(GDExtensionPtrUtilityFunction p_function, godot::Variant::Type p_return_type, godot::Variant& r_value, const void** p_args, int p_arg_count) {
    const GDExtensionConstTypePtr* args = reinterpret_cast<const GDExtensionConstTypePtr*>(p_args);

    GDE::VariantInternal::clear(&r_value);
    if (p_return_type == godot::Variant::NIL) {
        p_function(&r_value, args, p_arg_count);
    } else if (p_return_type == godot::Variant::OBJECT) {
        GDExtensionObjectPtr object = nullptr;
        p_function(&object, args, p_arg_count);
        if (object) {
            r_value = godot::internal::get_object_instance_binding(object);
        }
    } else {
        GDE::Variant::construct(p_return_type, r_value, nullptr, 0);
        p_function(GDE::VariantInternal::get_opaque_pointer(&r_value), args, p_arg_count);
    }
}

bool GDE::Variant::call_utility_function(const StringName& p_function, godot::Variant& r_value, ConstVariantPtrs p_args, int p_arg_count, GDExtensionCallError& r_error, String& r_reason) {
    return call_utility_function(ExtensionDB::get_utility_function_info(p_function), p_function, r_value, p_args, p_arg_count, r_error, r_reason);
}

bool GDE::Variant::call_utility_function(const godot::FunctionInfo* p_info, const StringName& p_function, godot::Variant& r_value, ConstVariantPtrs p_args, int p_arg_count, GDExtensionCallError& r_error, String& r_reason) {
    // GDExtension does not expose the engine's Variant-based Variant::call_utility_function, only the pointer call
    // form. Pointer calls take each argument as a pointer to its raw value (int64_t*, String*, ...), except for
    // Variant and vararg parameters which take a Variant*. This does the same argument checks and conversions the
    // engine does before a non-validated call, and then makes the pointer call.
    constexpr int MAX_ARGS = 16;

    r_error.error = GDEXTENSION_CALL_OK;
    r_error.argument = 0;
    r_error.expected = 0;

    // p_info is the function's ExtensionDB entry, resolved by the caller (the compiler resolves it once per call site).
    const FunctionInfo* info = p_info;
    if (!info) {
        r_error.error = GDEXTENSION_CALL_ERROR_INVALID_METHOD;
        return false;
    }

    const int arg_count = static_cast<int>(info->method.arguments.size());
    if (!info->ptr || (!info->is_vararg() && arg_count > MAX_ARGS)) {
        return _call_utility_function_expression(p_function, r_value, p_args, p_arg_count, r_error, r_reason);
    }

    const bool has_return = MethodUtils::has_return_value(info->method.return_val);
    const Type return_type = has_return ? info->method.return_val.type : godot::Variant::NIL;

    // Pointer calls drop the function's own call error. Functions that return a Variant (abs(), clamp(), max(), ...)
    // return null or an error message String when they fail, so those results are retried through the Expression
    // path, which reports the error. A function can also return null or a String legitimately (str_to_var()), which
    // only costs a retry.
    const bool retry_on_failure_value = has_return && return_type == godot::Variant::NIL;

    if (info->is_vararg()) {
        // Vararg utility functions take every argument as a Variant, so the arguments can be passed as they are.
        _call_utility_function_ptr(info->ptr, return_type, r_value, reinterpret_cast<const void**>(p_args), p_arg_count);

        if (retry_on_failure_value && _is_utility_function_failure_value(r_value)) {
            return _call_utility_function_expression(p_function, r_value, p_args, p_arg_count, r_error, r_reason);
        }
        return true;
    }

    if (p_arg_count != arg_count) {
        r_error.error = p_arg_count < arg_count ? GDEXTENSION_CALL_ERROR_TOO_FEW_ARGUMENTS : GDEXTENSION_CALL_ERROR_TOO_MANY_ARGUMENTS;
        r_error.expected = arg_count;
        return false;
    }

    const void* arg_ptrs[MAX_ARGS];
    GDExtensionObjectPtr arg_objects[MAX_ARGS];

    // Arguments that need converting to the parameter type are constructed here, and only those, since
    // constructing and destroying a Variant are each a call into the engine.
    alignas(godot::Variant) uint8_t converted_storage[MAX_ARGS * sizeof(godot::Variant)];
    godot::Variant* converted = reinterpret_cast<godot::Variant*>(converted_storage);
    int converted_count = 0;

    bool valid = true;
    for (int i = 0; i < arg_count; i++) {
        const godot::Variant* arg = p_args[i];
        const Type expected = info->method.arguments[i].type;
        const Type actual = GDE::VariantInternal::get_type(arg);

        if (expected == godot::Variant::NIL) {
            arg_ptrs[i] = arg;
            continue;
        }

        if (expected == godot::Variant::OBJECT) {
            if (actual != godot::Variant::OBJECT && actual != godot::Variant::NIL) {
                valid = false;
            } else {
                const Object* object = arg->operator Object*();
                arg_objects[i] = object ? object->_owner : nullptr;
                arg_ptrs[i] = &arg_objects[i];
                continue;
            }
        } else if (actual != expected) {
            if (!godot::Variant::can_convert_strict(actual, expected)) {
                valid = false;
            } else {
                godot::Variant* value = memnew_placement(&converted[converted_count++], godot::Variant);
                if (construct(expected, *value, &arg, 1).error != GDEXTENSION_CALL_OK) {
                    valid = false;
                }
                arg = value;
            }
        }

        if (!valid) {
            r_error.error = GDEXTENSION_CALL_ERROR_INVALID_ARGUMENT;
            r_error.argument = i;
            r_error.expected = expected;
            break;
        }

        arg_ptrs[i] = GDE::VariantInternal::get_opaque_pointer(arg);
    }

    if (valid) {
        _call_utility_function_ptr(info->ptr, return_type, r_value, arg_ptrs, arg_count);
    }

    for (int i = 0; i < converted_count; i++) {
        converted[i].~Variant();
    }

    if (valid && retry_on_failure_value && _is_utility_function_failure_value(r_value)) {
        return _call_utility_function_expression(p_function, r_value, p_args, p_arg_count, r_error, r_reason);
    }

    return valid;
}

bool GDE::Variant::call_utility_function(const StringName& p_function, godot::Variant& r_value, ConstVariantPtrs p_args, int p_arg_count, GDExtensionCallError& r_error) {
    String reason;
    return call_utility_function(p_function, r_value, p_args, p_arg_count, r_error, reason);
}

MethodInfo GDE::Variant::get_utility_function_method_info(const StringName& p_function) {
    ERR_FAIL_COND_V(!has_utility_function(p_function), {});
    return ExtensionDB::get_utility_function(p_function).method;
}

int GDE::Variant::get_utility_function_argument_count(const StringName& p_function) {
    ERR_FAIL_COND_V(!has_utility_function(p_function), 0);
    return ExtensionDB::get_utility_function(p_function).method.arguments.size();
}

GDE::Variant::Type GDE::Variant::get_utility_function_return_type(const StringName& p_function) {
    if (has_utility_function(p_function)) {
        return ExtensionDB::get_utility_function(p_function).method.return_val.type;
    }
    return godot::Variant::NIL;
}

GDE::Variant::UtilityFunctionType GDE::Variant::get_utility_function_type(const StringName& p_function) {
    ERR_FAIL_COND_V(!has_utility_function(p_function), UTILITY_FUNC_TYPE_GENERAL);

    const FunctionInfo& fi = ExtensionDB::get_utility_function(p_function);
    if (fi.category == StringName("math")) {
        return UTILITY_FUNC_TYPE_MATH;
    } else if (fi.category == StringName("random")) {
        return UTILITY_FUNC_TYPE_RANDOM;
    } else if (fi.category == StringName("general")) {
        return UTILITY_FUNC_TYPE_GENERAL;
    }

    ERR_FAIL_V_MSG(UTILITY_FUNC_TYPE_GENERAL, "Unknown function category: " + fi.category);
}

Object* GDE::Variant::get_validated_object_with_check(const godot::Variant& p_value, bool& r_previously_freed) {
    if (p_value.get_type() == godot::Variant::OBJECT) {
        Object* instance = p_value.get_validated_object();
        r_previously_freed = !instance && p_value.operator ObjectID() != ObjectID();
        return instance;
    } else {
        r_previously_freed = false;
        return nullptr;
    }
}

GDExtensionObjectPtr GDE::Variant::get_validated_object_ptr_with_check(const godot::Variant& p_value, bool& r_previously_freed) {
    if (GDE::VariantInternal::get_type(&p_value) != godot::Variant::OBJECT) {
        r_previously_freed = false;
        return nullptr;
    }

    // The same check as the engine's Variant::get_validated_object_with_check: look the object up by its id, so a
    // freed object is detected rather than dereferenced.
    const uint64_t id = GDE_INTERFACE(variant_get_object_instance_id)(p_value._native_ptr());
    GDExtensionObjectPtr object = id != 0 ? GDE_INTERFACE(object_get_instance_from_id)(id) : nullptr;
    r_previously_freed = !object && id != 0;
    return object;
}

GDExtensionObjectPtr GDE::Variant::get_object_ptr(const godot::Variant& p_value) {
    if (GDE::VariantInternal::get_type(&p_value) != godot::Variant::OBJECT) {
        return nullptr;
    }

    // Like the engine's godot::VariantInternal::get_object, this doesn't validate the object.
    static GDExtensionTypeFromVariantConstructorFunc to_object = nullptr;
    if (unlikely(!to_object)) {
        to_object = GDE_INTERFACE(get_variant_to_type_constructor)(GDEXTENSION_VARIANT_TYPE_OBJECT);
    }

    GDExtensionObjectPtr object = nullptr;
    to_object(&object, const_cast<GDExtensionVariantPtr>(p_value._native_ptr()));
    return object;
}

String GDE::Variant::get_call_error_text(const StringName& p_method, ConstVariantPtrs p_args, int p_arg_count, const GDExtensionCallError& r_error) {
    return get_call_error_text(nullptr, p_method, p_args, p_arg_count, r_error);
}

String GDE::Variant::get_call_error_text(Object* p_base, const StringName& p_method, ConstVariantPtrs p_args, int p_arg_count, const GDExtensionCallError& r_error) {
    String err_text;

    if (r_error.error == GDEXTENSION_CALL_ERROR_INVALID_ARGUMENT) {
        const int error_arg = r_error.argument;
        const String expected_type = godot::Variant::get_type_name(static_cast<Type>(r_error.expected));
        if (p_args) {
            const String arg_type = godot::Variant::get_type_name(p_args[error_arg]->get_type());
            err_text = "Cannot convert argument " + itos(error_arg + 1) + " from " + arg_type + " to " + expected_type;
        } else {
            err_text = "Cannot convert argument " + itos(error_arg + 1) + " from [missing argptr, type unknown] to " + expected_type;
        }
    } else if (r_error.error == GDEXTENSION_CALL_ERROR_TOO_MANY_ARGUMENTS) {
        err_text = "Method expected " + itos(r_error.expected) + " argument(s), but called with " + itos(p_arg_count);
    } else if (r_error.error == GDEXTENSION_CALL_ERROR_TOO_FEW_ARGUMENTS) {
        err_text = "Method expected " + itos(r_error.expected) + " argument(s), but called with " + itos(p_arg_count);
    } else if (r_error.error == GDEXTENSION_CALL_ERROR_INVALID_METHOD) {
        err_text = "Method not found";
    } else if (r_error.error == GDEXTENSION_CALL_ERROR_INSTANCE_IS_NULL) {
        err_text = "Instance is null";
    } else if (r_error.error == GDEXTENSION_CALL_ERROR_METHOD_NOT_CONST) {
        err_text = "Method not const in const instance";
    } else if (r_error.error == GDEXTENSION_CALL_OK) {
        return "Call OK";
    }

    String base_text;
    if (p_base) {
        base_text = p_base->get_class();
        Ref<Resource> script = p_base->get_script();
        if (script.is_valid() && ResourceUtils::is_file(script->get_path())) {
            base_text += "(" + script->get_path().get_file() + ")";
        }
        base_text += "::";
    }
    return "'" + base_text + String(p_method) + "': " + err_text;
}