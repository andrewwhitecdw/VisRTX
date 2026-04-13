// Copyright 2026 NVIDIA Corporation
// SPDX-License-Identifier: Apache-2.0

#include "tsd/core/DataTree.hpp"
#include "tsd/core/Logging.hpp"
#include "tsd/io/serialization.hpp"

#ifndef TSD_USE_USD
#define TSD_USE_USD 1
#endif

#if TSD_USE_USD

#include <anari/anari_cpp/ext/linalg.h>

#include <pxr/base/gf/matrix4d.h>
#include <pxr/base/gf/vec2d.h>
#include <pxr/base/gf/vec2f.h>
#include <pxr/base/gf/vec2i.h>
#include <pxr/base/gf/vec3d.h>
#include <pxr/base/gf/vec3f.h>
#include <pxr/base/gf/vec3i.h>
#include <pxr/base/gf/vec4d.h>
#include <pxr/base/gf/vec4f.h>
#include <pxr/base/gf/vec4i.h>
#include <pxr/base/tf/token.h>
#include <pxr/base/vt/array.h>
#include <pxr/base/vt/value.h>
#include <pxr/usd/sdf/valueTypeName.h>
#include <pxr/usd/usd/attribute.h>
#include <pxr/usd/usd/prim.h>
#include <pxr/usd/usd/stage.h>

#include <string>

namespace tsd::io {

namespace {

static const auto g_objectTypeMetadataKey = pxr::TfToken("tsd:anariObjectType");

std::string makeUniqueChildName(core::DataNode &parent, const std::string &base)
{
  std::string candidate = base;
  int suffix = 1;
  while (parent.child(candidate) != nullptr)
    candidate = base + "_" + std::to_string(suffix++);
  return candidate;
}

anari::math::int2 toInt2(const pxr::GfVec2i &v)
{
  return {v[0], v[1]};
}

anari::math::int3 toInt3(const pxr::GfVec3i &v)
{
  return {v[0], v[1], v[2]};
}

anari::math::int4 toInt4(const pxr::GfVec4i &v)
{
  return {v[0], v[1], v[2], v[3]};
}

anari::math::float2 toFloat2(const pxr::GfVec2f &v)
{
  return {v[0], v[1]};
}

anari::math::float3 toFloat3(const pxr::GfVec3f &v)
{
  return {v[0], v[1], v[2]};
}

anari::math::float4 toFloat4(const pxr::GfVec4f &v)
{
  return {v[0], v[1], v[2], v[3]};
}

anari::math::double2 toDouble2(const pxr::GfVec2d &v)
{
  return {v[0], v[1]};
}

anari::math::double3 toDouble3(const pxr::GfVec3d &v)
{
  return {v[0], v[1], v[2]};
}

anari::math::double4 toDouble4(const pxr::GfVec4d &v)
{
  return {v[0], v[1], v[2], v[3]};
}

anari::math::mat4 toMat4(const pxr::GfMatrix4d &m)
{
  anari::math::mat4 out = anari::math::identity;
  for (int i = 0; i < 4; ++i)
    for (int j = 0; j < 4; ++j)
      out[i][j] = static_cast<float>(m[i][j]);
  return out;
}

anari::DataType objectTypeFromString(const std::string &typeName)
{
  if (typeName == "ANARI_ARRAY1D")
    return ANARI_ARRAY1D;
  if (typeName == "ANARI_ARRAY2D")
    return ANARI_ARRAY2D;
  if (typeName == "ANARI_ARRAY3D")
    return ANARI_ARRAY3D;
  if (typeName == "ANARI_CAMERA")
    return ANARI_CAMERA;
  if (typeName == "ANARI_DEVICE")
    return ANARI_DEVICE;
  if (typeName == "ANARI_GEOMETRY")
    return ANARI_GEOMETRY;
  if (typeName == "ANARI_GROUP")
    return ANARI_GROUP;
  if (typeName == "ANARI_INSTANCE")
    return ANARI_INSTANCE;
  if (typeName == "ANARI_LIGHT")
    return ANARI_LIGHT;
  if (typeName == "ANARI_MATERIAL")
    return ANARI_MATERIAL;
  if (typeName == "ANARI_RENDERER")
    return ANARI_RENDERER;
  if (typeName == "ANARI_SAMPLER")
    return ANARI_SAMPLER;
  if (typeName == "ANARI_SPATIAL_FIELD")
    return ANARI_SPATIAL_FIELD;
  if (typeName == "ANARI_SURFACE")
    return ANARI_SURFACE;
  if (typeName == "ANARI_VOLUME")
    return ANARI_VOLUME;
  if (typeName == "ANARI_WORLD")
    return ANARI_WORLD;
  return ANARI_UNKNOWN;
}

bool isFloat2Like(const pxr::SdfValueTypeName &typeName)
{
  return typeName == pxr::SdfValueTypeNames->Float2
      || typeName == pxr::SdfValueTypeNames->TexCoord2f;
}

bool isFloat3Like(const pxr::SdfValueTypeName &typeName)
{
  return typeName == pxr::SdfValueTypeNames->Float3
      || typeName == pxr::SdfValueTypeNames->Color3f
      || typeName == pxr::SdfValueTypeNames->Normal3f
      || typeName == pxr::SdfValueTypeNames->Point3f
      || typeName == pxr::SdfValueTypeNames->Vector3f;
}

bool isFloat2ArrayLike(const pxr::SdfValueTypeName &typeName)
{
  return typeName == pxr::SdfValueTypeNames->Float2Array
      || typeName == pxr::SdfValueTypeNames->TexCoord2fArray;
}

bool isFloat3ArrayLike(const pxr::SdfValueTypeName &typeName)
{
  return typeName == pxr::SdfValueTypeNames->Float3Array
      || typeName == pxr::SdfValueTypeNames->Color3fArray
      || typeName == pxr::SdfValueTypeNames->Normal3fArray
      || typeName == pxr::SdfValueTypeNames->Point3fArray
      || typeName == pxr::SdfValueTypeNames->Vector3fArray;
}

void logDroppedAttribute(const pxr::UsdAttribute &attr, const char *reason = nullptr)
{
  const auto path = attr.GetPath().GetString();
  const auto typeName = attr.GetTypeName().GetAsToken().GetString();
  if (reason) {
    core::logWarning("[usdToDataTree] dropping '%s' (%s): %s",
        path.c_str(),
        typeName.c_str(),
        reason);
  } else {
    core::logWarning("[usdToDataTree] dropping '%s' (%s): unsupported USD type",
        path.c_str(),
        typeName.c_str());
  }
}

template <typename T>
bool setScalarValue(pxr::UsdAttribute &attr, core::DataNode &node)
{
  T value{};
  if (!attr.Get(&value)) {
    logDroppedAttribute(attr, "failed to read authored value");
    return false;
  }
  node = value;
  return true;
}

template <typename USDT, typename TSDT, typename Converter>
bool setArrayValue(
    pxr::UsdAttribute &attr, core::DataNode &node, anari::DataType type, Converter &&convert)
{
  pxr::VtArray<USDT> values;
  if (!attr.Get(&values)) {
    logDroppedAttribute(attr, "failed to read authored value");
    return false;
  }

  auto *dst = static_cast<TSDT *>(node.setValueAsArray(type, values.size()));
  for (size_t i = 0; i < values.size(); ++i)
    dst[i] = convert(values[i]);
  return true;
}

bool setTokenArrayValue(pxr::UsdAttribute &attr, core::DataNode &node)
{
  pxr::VtArray<pxr::TfToken> values;
  if (!attr.Get(&values)) {
    logDroppedAttribute(attr, "failed to read authored value");
    return false;
  }

  for (size_t i = 0; i < values.size(); ++i)
    node[std::to_string(i)] = values[i].GetString();

  return true;
}

void importAttribute(pxr::UsdAttribute attr, core::DataNode &parent)
{
  const auto attrName = makeUniqueChildName(parent, attr.GetName().GetString());
  auto &node = parent[attrName];
  const auto typeName = attr.GetTypeName();

  if (typeName == pxr::SdfValueTypeNames->UInt64) {
    uint64_t value = 0;
    if (!attr.Get(&value)) {
      parent.remove(attrName);
      logDroppedAttribute(attr, "failed to read authored value");
      return;
    }

    const auto typeMetadata = attr.GetCustomDataByKey(g_objectTypeMetadataKey);
    if (typeMetadata.IsHolding<std::string>()) {
      const auto type = objectTypeFromString(typeMetadata.UncheckedGet<std::string>());
      if (type != ANARI_UNKNOWN) {
        node.setValueObject(type, static_cast<size_t>(value));
        return;
      }

      logDroppedAttribute(attr, "unrecognized ANARI object type metadata");
    }

    node = value;
    return;
  }

  if (typeName == pxr::SdfValueTypeNames->Bool) {
    if (!setScalarValue<bool>(attr, node))
      parent.remove(attrName);
  } else if (typeName == pxr::SdfValueTypeNames->Int) {
    if (!setScalarValue<int32_t>(attr, node))
      parent.remove(attrName);
  } else if (typeName == pxr::SdfValueTypeNames->UInt) {
    if (!setScalarValue<uint32_t>(attr, node))
      parent.remove(attrName);
  } else if (typeName == pxr::SdfValueTypeNames->Int64) {
    if (!setScalarValue<int64_t>(attr, node))
      parent.remove(attrName);
  } else if (typeName == pxr::SdfValueTypeNames->Float) {
    if (!setScalarValue<float>(attr, node))
      parent.remove(attrName);
  } else if (typeName == pxr::SdfValueTypeNames->Double) {
    if (!setScalarValue<double>(attr, node))
      parent.remove(attrName);
  } else if (typeName == pxr::SdfValueTypeNames->String) {
    std::string value;
    if (!attr.Get(&value)) {
      parent.remove(attrName);
      logDroppedAttribute(attr, "failed to read authored value");
      return;
    }
    node = value;
  } else if (typeName == pxr::SdfValueTypeNames->Token) {
    pxr::TfToken value;
    if (!attr.Get(&value)) {
      parent.remove(attrName);
      logDroppedAttribute(attr, "failed to read authored value");
      return;
    }
    node = value.GetString();
  } else if (typeName == pxr::SdfValueTypeNames->TokenArray) {
    if (!setTokenArrayValue(attr, node))
      parent.remove(attrName);
  } else if (typeName == pxr::SdfValueTypeNames->Int2) {
    pxr::GfVec2i value;
    if (!attr.Get(&value)) {
      parent.remove(attrName);
      logDroppedAttribute(attr, "failed to read authored value");
      return;
    }
    node.setValue<anari::math::int2>(toInt2(value));
  } else if (typeName == pxr::SdfValueTypeNames->Int3) {
    pxr::GfVec3i value;
    if (!attr.Get(&value)) {
      parent.remove(attrName);
      logDroppedAttribute(attr, "failed to read authored value");
      return;
    }
    node.setValue<anari::math::int3>(toInt3(value));
  } else if (typeName == pxr::SdfValueTypeNames->Int4) {
    pxr::GfVec4i value;
    if (!attr.Get(&value)) {
      parent.remove(attrName);
      logDroppedAttribute(attr, "failed to read authored value");
      return;
    }
    node.setValue<anari::math::int4>(toInt4(value));
  } else if (isFloat2Like(typeName)) {
    pxr::GfVec2f value;
    if (!attr.Get(&value)) {
      parent.remove(attrName);
      logDroppedAttribute(attr, "failed to read authored value");
      return;
    }
    node.setValue<anari::math::float2>(toFloat2(value));
  } else if (isFloat3Like(typeName)) {
    pxr::GfVec3f value;
    if (!attr.Get(&value)) {
      parent.remove(attrName);
      logDroppedAttribute(attr, "failed to read authored value");
      return;
    }
    node.setValue<anari::math::float3>(toFloat3(value));
  } else if (typeName == pxr::SdfValueTypeNames->Float4) {
    pxr::GfVec4f value;
    if (!attr.Get(&value)) {
      parent.remove(attrName);
      logDroppedAttribute(attr, "failed to read authored value");
      return;
    }
    node.setValue<anari::math::float4>(toFloat4(value));
  } else if (typeName == pxr::SdfValueTypeNames->Double2) {
    pxr::GfVec2d value;
    if (!attr.Get(&value)) {
      parent.remove(attrName);
      logDroppedAttribute(attr, "failed to read authored value");
      return;
    }
    const auto converted = toDouble2(value);
    node.setValue(ANARI_FLOAT64_VEC2, &converted);
  } else if (typeName == pxr::SdfValueTypeNames->Double3) {
    pxr::GfVec3d value;
    if (!attr.Get(&value)) {
      parent.remove(attrName);
      logDroppedAttribute(attr, "failed to read authored value");
      return;
    }
    const auto converted = toDouble3(value);
    node.setValue(ANARI_FLOAT64_VEC3, &converted);
  } else if (typeName == pxr::SdfValueTypeNames->Double4) {
    pxr::GfVec4d value;
    if (!attr.Get(&value)) {
      parent.remove(attrName);
      logDroppedAttribute(attr, "failed to read authored value");
      return;
    }
    const auto converted = toDouble4(value);
    node.setValue(ANARI_FLOAT64_VEC4, &converted);
  } else if (typeName == pxr::SdfValueTypeNames->Matrix4d) {
    pxr::GfMatrix4d value;
    if (!attr.Get(&value)) {
      parent.remove(attrName);
      logDroppedAttribute(attr, "failed to read authored value");
      return;
    }
    node.setValue<anari::math::mat4>(toMat4(value));
  } else if (typeName == pxr::SdfValueTypeNames->BoolArray) {
    if (!setArrayValue<bool, bool>(attr, node, ANARI_BOOL, [](bool v) { return v; }))
      parent.remove(attrName);
  } else if (typeName == pxr::SdfValueTypeNames->IntArray) {
    if (!setArrayValue<int32_t, int32_t>(
            attr, node, ANARI_INT32, [](int32_t v) { return v; }))
      parent.remove(attrName);
  } else if (typeName == pxr::SdfValueTypeNames->UIntArray) {
    if (!setArrayValue<uint32_t, uint32_t>(
            attr, node, ANARI_UINT32, [](uint32_t v) { return v; }))
      parent.remove(attrName);
  } else if (typeName == pxr::SdfValueTypeNames->Int64Array) {
    if (!setArrayValue<int64_t, int64_t>(
            attr, node, ANARI_INT64, [](int64_t v) { return v; }))
      parent.remove(attrName);
  } else if (typeName == pxr::SdfValueTypeNames->UInt64Array) {
    if (!setArrayValue<uint64_t, uint64_t>(
            attr, node, ANARI_UINT64, [](uint64_t v) { return v; }))
      parent.remove(attrName);
  } else if (typeName == pxr::SdfValueTypeNames->FloatArray) {
    if (!setArrayValue<float, float>(
            attr, node, ANARI_FLOAT32, [](float v) { return v; }))
      parent.remove(attrName);
  } else if (typeName == pxr::SdfValueTypeNames->DoubleArray) {
    if (!setArrayValue<double, double>(
            attr, node, ANARI_FLOAT64, [](double v) { return v; }))
      parent.remove(attrName);
  } else if (typeName == pxr::SdfValueTypeNames->Int2Array) {
    if (!setArrayValue<pxr::GfVec2i, anari::math::int2>(
            attr, node, ANARI_INT32_VEC2, [](const auto &v) { return toInt2(v); }))
      parent.remove(attrName);
  } else if (typeName == pxr::SdfValueTypeNames->Int3Array) {
    if (!setArrayValue<pxr::GfVec3i, anari::math::int3>(
            attr, node, ANARI_INT32_VEC3, [](const auto &v) { return toInt3(v); }))
      parent.remove(attrName);
  } else if (typeName == pxr::SdfValueTypeNames->Int4Array) {
    if (!setArrayValue<pxr::GfVec4i, anari::math::int4>(
            attr, node, ANARI_INT32_VEC4, [](const auto &v) { return toInt4(v); }))
      parent.remove(attrName);
  } else if (isFloat2ArrayLike(typeName)) {
    if (!setArrayValue<pxr::GfVec2f, anari::math::float2>(
            attr, node, ANARI_FLOAT32_VEC2, [](const auto &v) { return toFloat2(v); }))
      parent.remove(attrName);
  } else if (isFloat3ArrayLike(typeName)) {
    if (!setArrayValue<pxr::GfVec3f, anari::math::float3>(
            attr, node, ANARI_FLOAT32_VEC3, [](const auto &v) { return toFloat3(v); }))
      parent.remove(attrName);
  } else if (typeName == pxr::SdfValueTypeNames->Float4Array) {
    if (!setArrayValue<pxr::GfVec4f, anari::math::float4>(
            attr, node, ANARI_FLOAT32_VEC4, [](const auto &v) { return toFloat4(v); }))
      parent.remove(attrName);
  } else if (typeName == pxr::SdfValueTypeNames->Double2Array) {
    if (!setArrayValue<pxr::GfVec2d, anari::math::double2>(
            attr, node, ANARI_FLOAT64_VEC2, [](const auto &v) { return toDouble2(v); }))
      parent.remove(attrName);
  } else if (typeName == pxr::SdfValueTypeNames->Double3Array) {
    if (!setArrayValue<pxr::GfVec3d, anari::math::double3>(
            attr, node, ANARI_FLOAT64_VEC3, [](const auto &v) { return toDouble3(v); }))
      parent.remove(attrName);
  } else if (typeName == pxr::SdfValueTypeNames->Double4Array) {
    if (!setArrayValue<pxr::GfVec4d, anari::math::double4>(
            attr, node, ANARI_FLOAT64_VEC4, [](const auto &v) { return toDouble4(v); }))
      parent.remove(attrName);
  } else if (typeName == pxr::SdfValueTypeNames->Matrix4dArray) {
    if (!setArrayValue<pxr::GfMatrix4d, anari::math::mat4>(
            attr, node, ANARI_FLOAT32_MAT4, [](const auto &v) { return toMat4(v); }))
      parent.remove(attrName);
  } else {
    parent.remove(attrName);
    logDroppedAttribute(attr);
  }
}

void importPrimContents(const pxr::UsdPrim &prim, core::DataNode &node)
{
  for (const auto &childPrim : prim.GetChildren())
    importPrimContents(childPrim, node[childPrim.GetName().GetString()]);

  for (auto attr : prim.GetAuthoredAttributes())
    importAttribute(attr, node);
}

} // namespace

bool usdToDataTree(const char *filename, core::DataTree &tree)
{
  tree.root().reset();

  auto stage = pxr::UsdStage::Open(filename);
  if (!stage) {
    core::logError("[usdToDataTree] failed to open USD stage: %s",
        filename ? filename : "<null>");
    return false;
  }

  if (auto defaultPrim = stage->GetDefaultPrim()) {
    importPrimContents(defaultPrim, tree.root());
    return true;
  }

  for (const auto &prim : stage->GetPseudoRoot().GetChildren())
    importPrimContents(prim, tree.root()[prim.GetName().GetString()]);

  return true;
}

} // namespace tsd::io

#else

namespace tsd::io {

bool usdToDataTree(const char *, core::DataTree &)
{
  core::logError("[usdToDataTree] USD not enabled in TSD build.");
  return false;
}

} // namespace tsd::io

#endif
