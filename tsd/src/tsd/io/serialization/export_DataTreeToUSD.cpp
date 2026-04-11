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
#include <anari/frontend/anari_enums.h>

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
#include <pxr/usd/sdf/path.h>
#include <pxr/usd/sdf/types.h>
#include <pxr/usd/usd/attribute.h>
#include <pxr/usd/usd/prim.h>
#include <pxr/usd/usd/stage.h>
#include <pxr/usd/usdGeom/scope.h>

#include <cctype>
#include <cstdint>
#include <string>
#include <string_view>
#include <unordered_set>

namespace tsd::io {

namespace {

static const auto g_rootPath = pxr::SdfPath("/DataTree");
static const auto g_objectTypeMetadataKey = pxr::TfToken("tsd:anariObjectType");

std::string sanitizeIdentifier(
    std::string_view input, std::string_view fallback = "node")
{
  std::string out;
  out.reserve(input.size());

  for (char c : input) {
    const auto uc = static_cast<unsigned char>(c);
    out.push_back(std::isalnum(uc) || c == '_' ? c : '_');
  }

  if (out.empty())
    out = std::string(fallback);

  if (std::isdigit(static_cast<unsigned char>(out.front())))
    out.insert(out.begin(), '_');

  return out;
}

std::string makeUniqueName(
    std::unordered_set<std::string> &usedNames, const std::string &base)
{
  std::string candidate = base;
  int suffix = 1;
  while (!usedNames.insert(candidate).second)
    candidate = base + "_" + std::to_string(suffix++);
  return candidate;
}

std::string appendNodePath(const std::string &parent, std::string_view child)
{
  if (parent.empty())
    return std::string(child);
  return parent + "/" + std::string(child);
}

void logDroppedNode(
    const std::string &path, anari::DataType type, const char *reason = nullptr)
{
  if (reason) {
    core::logWarning("[dataTreeToUSD] dropping '%s' (%s): %s",
        path.c_str(),
        anari::toString(type),
        reason);
  } else {
    core::logWarning("[dataTreeToUSD] dropping '%s' (%s): no direct USD type",
        path.c_str(),
        anari::toString(type));
  }
}

template <typename Src, typename Dst, typename Converter>
pxr::VtArray<Dst> convertArray(
    const void *src, size_t count, Converter &&convertElement)
{
  auto *typedSrc = static_cast<const Src *>(src);
  pxr::VtArray<Dst> out(count);
  for (size_t i = 0; i < count; ++i)
    out[i] = convertElement(typedSrc[i]);
  return out;
}

template <typename T>
pxr::VtArray<T> copyArray(const void *src, size_t count)
{
  return convertArray<T, T>(src, count, [](const T &v) { return v; });
}

pxr::GfVec2f toGfVec2f(const anari::math::float2 &v)
{
  return {v.x, v.y};
}

pxr::GfVec3f toGfVec3f(const anari::math::float3 &v)
{
  return {v.x, v.y, v.z};
}

pxr::GfVec4f toGfVec4f(const anari::math::float4 &v)
{
  return {v.x, v.y, v.z, v.w};
}

pxr::GfVec2d toGfVec2d(const anari::math::float2 &v)
{
  return {double(v.x), double(v.y)};
}

pxr::GfVec3d toGfVec3d(const anari::math::float3 &v)
{
  return {double(v.x), double(v.y), double(v.z)};
}

pxr::GfVec4d toGfVec4d(const anari::math::float4 &v)
{
  return {double(v.x), double(v.y), double(v.z), double(v.w)};
}

pxr::GfVec2d toGfVec2d(const anari::math::double2 &v)
{
  return {v.x, v.y};
}

pxr::GfVec3d toGfVec3d(const anari::math::double3 &v)
{
  return {v.x, v.y, v.z};
}

pxr::GfVec4d toGfVec4d(const anari::math::double4 &v)
{
  return {v.x, v.y, v.z, v.w};
}

pxr::GfVec2i toGfVec2i(const anari::math::int2 &v)
{
  return {v.x, v.y};
}

pxr::GfVec3i toGfVec3i(const anari::math::int3 &v)
{
  return {v.x, v.y, v.z};
}

pxr::GfVec4i toGfVec4i(const anari::math::int4 &v)
{
  return {v.x, v.y, v.z, v.w};
}

pxr::GfMatrix4d toGfMatrix4d(const anari::math::mat4 &m)
{
  return pxr::GfMatrix4d(m[0][0],
      m[0][1],
      m[0][2],
      m[0][3],
      m[1][0],
      m[1][1],
      m[1][2],
      m[1][3],
      m[2][0],
      m[2][1],
      m[2][2],
      m[2][3],
      m[3][0],
      m[3][1],
      m[3][2],
      m[3][3]);
}

bool setScalarAttribute(
    pxr::UsdAttribute &attr, const core::DataNode &node, anari::DataType type)
{
  switch (type) {
  case ANARI_BOOL:
    return attr.Set(node.getValueAs<bool>());
  case ANARI_INT32:
    return attr.Set(node.getValueAs<int32_t>());
  case ANARI_UINT32:
    return attr.Set(node.getValueAs<uint32_t>());
  case ANARI_INT64:
    return attr.Set(node.getValueAs<int64_t>());
  case ANARI_UINT64:
    return attr.Set(node.getValueAs<uint64_t>());
  case ANARI_FLOAT32:
    return attr.Set(node.getValueAs<float>());
  case ANARI_FLOAT64:
    return attr.Set(node.getValueAs<double>());
  case ANARI_STRING:
    return attr.Set(node.getValueAs<std::string>());
  case ANARI_INT32_VEC2:
    return attr.Set(toGfVec2i(node.getValueAs<anari::math::int2>()));
  case ANARI_INT32_VEC3:
    return attr.Set(toGfVec3i(node.getValueAs<anari::math::int3>()));
  case ANARI_INT32_VEC4:
    return attr.Set(toGfVec4i(node.getValueAs<anari::math::int4>()));
  case ANARI_FLOAT32_VEC2:
    return attr.Set(toGfVec2f(node.getValueAs<anari::math::float2>()));
  case ANARI_FLOAT32_VEC3:
    return attr.Set(toGfVec3f(node.getValueAs<anari::math::float3>()));
  case ANARI_FLOAT32_VEC4:
    return attr.Set(toGfVec4f(node.getValueAs<anari::math::float4>()));
  case ANARI_FLOAT64_VEC2:
    return attr.Set(toGfVec2d(node.getValueAs<anari::math::double2>()));
  case ANARI_FLOAT64_VEC3:
    return attr.Set(toGfVec3d(node.getValueAs<anari::math::double3>()));
  case ANARI_FLOAT64_VEC4:
    return attr.Set(toGfVec4d(node.getValueAs<anari::math::double4>()));
  case ANARI_FLOAT32_MAT4:
    return attr.Set(toGfMatrix4d(node.getValueAs<anari::math::mat4>()));
  default:
    return false;
  }
}

const pxr::SdfValueTypeName *scalarTypeName(anari::DataType type)
{
  switch (type) {
  case ANARI_BOOL:
    return &pxr::SdfValueTypeNames->Bool;
  case ANARI_INT32:
    return &pxr::SdfValueTypeNames->Int;
  case ANARI_UINT32:
    return &pxr::SdfValueTypeNames->UInt;
  case ANARI_INT64:
    return &pxr::SdfValueTypeNames->Int64;
  case ANARI_UINT64:
    return &pxr::SdfValueTypeNames->UInt64;
  case ANARI_FLOAT32:
    return &pxr::SdfValueTypeNames->Float;
  case ANARI_FLOAT64:
    return &pxr::SdfValueTypeNames->Double;
  case ANARI_STRING:
    return &pxr::SdfValueTypeNames->String;
  case ANARI_INT32_VEC2:
    return &pxr::SdfValueTypeNames->Int2;
  case ANARI_INT32_VEC3:
    return &pxr::SdfValueTypeNames->Int3;
  case ANARI_INT32_VEC4:
    return &pxr::SdfValueTypeNames->Int4;
  case ANARI_FLOAT32_VEC2:
    return &pxr::SdfValueTypeNames->Float2;
  case ANARI_FLOAT32_VEC3:
    return &pxr::SdfValueTypeNames->Float3;
  case ANARI_FLOAT32_VEC4:
    return &pxr::SdfValueTypeNames->Float4;
  case ANARI_FLOAT64_VEC2:
    return &pxr::SdfValueTypeNames->Double2;
  case ANARI_FLOAT64_VEC3:
    return &pxr::SdfValueTypeNames->Double3;
  case ANARI_FLOAT64_VEC4:
    return &pxr::SdfValueTypeNames->Double4;
  case ANARI_FLOAT32_MAT4:
    return &pxr::SdfValueTypeNames->Matrix4d;
  default:
    return nullptr;
  }
}

bool setArrayAttribute(pxr::UsdAttribute &attr,
    const void *ptr,
    size_t count,
    anari::DataType type)
{
  switch (type) {
  case ANARI_BOOL:
    return attr.Set(copyArray<bool>(ptr, count));
  case ANARI_INT32:
    return attr.Set(copyArray<int32_t>(ptr, count));
  case ANARI_UINT32:
    return attr.Set(copyArray<uint32_t>(ptr, count));
  case ANARI_INT64:
    return attr.Set(copyArray<int64_t>(ptr, count));
  case ANARI_UINT64:
    return attr.Set(copyArray<uint64_t>(ptr, count));
  case ANARI_FLOAT32:
    return attr.Set(copyArray<float>(ptr, count));
  case ANARI_FLOAT64:
    return attr.Set(copyArray<double>(ptr, count));
  case ANARI_INT32_VEC2:
    return attr.Set(convertArray<anari::math::int2, pxr::GfVec2i>(
        ptr, count, [](const auto &v) { return toGfVec2i(v); }));
  case ANARI_INT32_VEC3:
    return attr.Set(convertArray<anari::math::int3, pxr::GfVec3i>(
        ptr, count, [](const auto &v) { return toGfVec3i(v); }));
  case ANARI_INT32_VEC4:
    return attr.Set(convertArray<anari::math::int4, pxr::GfVec4i>(
        ptr, count, [](const auto &v) { return toGfVec4i(v); }));
  case ANARI_FLOAT32_VEC2:
    return attr.Set(convertArray<anari::math::float2, pxr::GfVec2f>(
        ptr, count, [](const auto &v) { return toGfVec2f(v); }));
  case ANARI_FLOAT32_VEC3:
    return attr.Set(convertArray<anari::math::float3, pxr::GfVec3f>(
        ptr, count, [](const auto &v) { return toGfVec3f(v); }));
  case ANARI_FLOAT32_VEC4:
    return attr.Set(convertArray<anari::math::float4, pxr::GfVec4f>(
        ptr, count, [](const auto &v) { return toGfVec4f(v); }));
  case ANARI_FLOAT64_VEC2:
    return attr.Set(convertArray<anari::math::double2, pxr::GfVec2d>(
        ptr, count, [](const auto &v) { return toGfVec2d(v); }));
  case ANARI_FLOAT64_VEC3:
    return attr.Set(convertArray<anari::math::double3, pxr::GfVec3d>(
        ptr, count, [](const auto &v) { return toGfVec3d(v); }));
  case ANARI_FLOAT64_VEC4:
    return attr.Set(convertArray<anari::math::double4, pxr::GfVec4d>(
        ptr, count, [](const auto &v) { return toGfVec4d(v); }));
  case ANARI_FLOAT32_MAT4:
    return attr.Set(convertArray<anari::math::mat4, pxr::GfMatrix4d>(
        ptr, count, [](const auto &v) { return toGfMatrix4d(v); }));
  default:
    return false;
  }
}

const pxr::SdfValueTypeName *arrayTypeName(anari::DataType type)
{
  switch (type) {
  case ANARI_BOOL:
    return &pxr::SdfValueTypeNames->BoolArray;
  case ANARI_INT32:
    return &pxr::SdfValueTypeNames->IntArray;
  case ANARI_UINT32:
    return &pxr::SdfValueTypeNames->UIntArray;
  case ANARI_INT64:
    return &pxr::SdfValueTypeNames->Int64Array;
  case ANARI_UINT64:
    return &pxr::SdfValueTypeNames->UInt64Array;
  case ANARI_FLOAT32:
    return &pxr::SdfValueTypeNames->FloatArray;
  case ANARI_FLOAT64:
    return &pxr::SdfValueTypeNames->DoubleArray;
  case ANARI_INT32_VEC2:
    return &pxr::SdfValueTypeNames->Int2Array;
  case ANARI_INT32_VEC3:
    return &pxr::SdfValueTypeNames->Int3Array;
  case ANARI_INT32_VEC4:
    return &pxr::SdfValueTypeNames->Int4Array;
  case ANARI_FLOAT32_VEC2:
    return &pxr::SdfValueTypeNames->Float2Array;
  case ANARI_FLOAT32_VEC3:
    return &pxr::SdfValueTypeNames->Float3Array;
  case ANARI_FLOAT32_VEC4:
    return &pxr::SdfValueTypeNames->Float4Array;
  case ANARI_FLOAT64_VEC2:
    return &pxr::SdfValueTypeNames->Double2Array;
  case ANARI_FLOAT64_VEC3:
    return &pxr::SdfValueTypeNames->Double3Array;
  case ANARI_FLOAT64_VEC4:
    return &pxr::SdfValueTypeNames->Double4Array;
  case ANARI_FLOAT32_MAT4:
    return &pxr::SdfValueTypeNames->Matrix4dArray;
  default:
    return nullptr;
  }
}

void writeLeafNode(const core::DataNode &node,
    pxr::UsdPrim &parentPrim,
    const std::string &nodePath,
    std::unordered_set<std::string> &usedAttrNames)
{
  const auto attrName =
      makeUniqueName(usedAttrNames, sanitizeIdentifier(node.name(), "value"));
  const auto attrToken = pxr::TfToken(attrName);

  if (node.holdsObjectIdx()) {
    anari::DataType type = ANARI_UNKNOWN;
    size_t idx = 0;
    node.getValueAsObjectIdx(&type, &idx);

    auto attr = parentPrim.CreateAttribute(attrToken,
        pxr::SdfValueTypeNames->UInt64,
        true,
        pxr::SdfVariabilityUniform);
    attr.Set(uint64_t(idx));
    attr.SetCustomDataByKey(
        g_objectTypeMetadataKey, pxr::VtValue(std::string(anari::toString(type))));
    return;
  }

  if (node.holdsArray()) {
    anari::DataType type = ANARI_UNKNOWN;
    const void *ptr = nullptr;
    size_t count = 0;
    node.getValueAsArray(&type, &ptr, &count);

    if (count == 0 || ptr == nullptr) {
      logDroppedNode(nodePath, type, "array is empty");
      return;
    }

    const auto *typeName = arrayTypeName(type);
    if (!typeName) {
      logDroppedNode(nodePath, type);
      return;
    }

    auto attr = parentPrim.CreateAttribute(
        attrToken, *typeName, true, pxr::SdfVariabilityUniform);
    if (!setArrayAttribute(attr, ptr, count, type))
      logDroppedNode(nodePath, type);
    return;
  }

  const auto type = node.getValue().type();
  if (type == ANARI_UNKNOWN)
    return;

  const auto *typeName = scalarTypeName(type);
  if (!typeName) {
    logDroppedNode(nodePath, type);
    return;
  }

  auto attr = parentPrim.CreateAttribute(
      attrToken, *typeName, true, pxr::SdfVariabilityUniform);
  if (!setScalarAttribute(attr, node, type))
    logDroppedNode(nodePath, type);
}

void populatePrim(
    const core::DataNode &srcNode, pxr::UsdPrim &dstPrim, const std::string &path)
{
  std::unordered_set<std::string> usedPrimNames;
  std::unordered_set<std::string> usedAttrNames;

  for (size_t i = 0; i < srcNode.numChildren(); ++i) {
    auto *child = srcNode.child(i);
    if (!child)
      continue;

    const auto childPath = appendNodePath(path, child->name());

    if (child->isLeaf()) {
      writeLeafNode(*child, dstPrim, childPath, usedAttrNames);
      continue;
    }

    auto childName = makeUniqueName(
        usedPrimNames, sanitizeIdentifier(child->name(), "node"));
    auto childPathUsd = dstPrim.GetPath().AppendChild(pxr::TfToken(childName));
    auto childScope = pxr::UsdGeomScope::Define(dstPrim.GetStage(), childPathUsd);
    auto childPrim = childScope.GetPrim();
    populatePrim(*child, childPrim, childPath);
  }
}

} // namespace

void dataTreeToUSD(const core::DataTree &tree, const char *filename)
{
  auto stage = pxr::UsdStage::CreateNew(filename);
  if (!stage) {
    core::logError("[dataTreeToUSD] failed to create USD stage for file: %s",
        filename ? filename : "<null>");
    return;
  }

  auto rootScope = pxr::UsdGeomScope::Define(stage, g_rootPath);
  auto rootPrim = rootScope.GetPrim();
  stage->SetDefaultPrim(rootPrim);

  populatePrim(tree.root(), rootPrim, "");
  if (!stage->GetRootLayer()->Save()) {
    core::logError("[dataTreeToUSD] failed to save USD stage to file: %s",
        filename ? filename : "<null>");
  }
}

} // namespace tsd::io

#else

namespace tsd::io {

void dataTreeToUSD(const core::DataTree &, const char *)
{
  core::logError("[dataTreeToUSD] USD not enabled in TSD build.");
}

} // namespace tsd::io

#endif
