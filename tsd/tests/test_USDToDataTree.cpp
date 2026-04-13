// Copyright 2026 NVIDIA Corporation
// SPDX-License-Identifier: Apache-2.0

#include "catch.hpp"

#include "tsd/core/DataTree.hpp"
#include "tsd/core/Logging.hpp"
#include "tsd/io/serialization.hpp"

#include <anari/anari_cpp/ext/linalg.h>

#include <pxr/base/gf/matrix4d.h>
#include <pxr/base/gf/vec3f.h>
#include <pxr/usd/sdf/assetPath.h>
#include <pxr/usd/sdf/path.h>
#include <pxr/usd/sdf/types.h>
#include <pxr/usd/usd/attribute.h>
#include <pxr/usd/usd/prim.h>
#include <pxr/usd/usd/stage.h>

#include <filesystem>
#include <string>
#include <vector>

namespace {

struct LoggingScope
{
  std::vector<std::string> messages;

  LoggingScope()
  {
    tsd::core::setLoggingCallback(
        [this](tsd::core::LogLevel, std::string message) {
          messages.push_back(std::move(message));
        });
  }

  ~LoggingScope()
  {
    tsd::core::setNoLogging();
  }
};

} // namespace

SCENARIO("tsd::io::usdToDataTree imports stages emitted by dataTreeToUSD",
    "[DataTree][USD]")
{
  tsd::core::DataTree srcTree;

  srcTree.root()["settings"]["name"] = std::string("demo");
  srcTree.root()["settings"]["samples"] = int32_t(8);
  srcTree.root()["enabled"] = true;
  srcTree.root()["meshRef"].setValueObject(ANARI_GEOMETRY, 42);

  anari::math::float3 points[2] = {
      anari::math::float3(1.f, 2.f, 3.f),
      anari::math::float3(4.f, 5.f, 6.f)};
  srcTree.root()["pointArray"].setValueAsArray(ANARI_FLOAT32_VEC3, points, 2);

  anari::math::mat4 xfm = anari::math::identity;
  xfm[3][0] = 7.f;
  xfm[3][1] = 8.f;
  xfm[3][2] = 9.f;
  srcTree.root()["settings"]["xfm"].setValue(ANARI_FLOAT32_MAT4, &xfm);

  auto outputPath =
      (std::filesystem::temp_directory_path() / "tsd_usd_to_datatree_roundtrip.usda")
          .string();
  tsd::io::dataTreeToUSD(srcTree, outputPath.c_str());

  tsd::core::DataTree imported;
  REQUIRE(tsd::io::usdToDataTree(outputPath.c_str(), imported));

  REQUIRE(imported.root().child("DataTree") == nullptr);
  REQUIRE(imported.root().child("settings") != nullptr);

  const auto *settings = imported.root().child("settings");
  REQUIRE(settings->child("name")->getValueAs<std::string>() == "demo");
  REQUIRE(settings->child("samples")->getValueAs<int32_t>() == 8);

  REQUIRE(imported.root().child("enabled")->getValueAs<bool>());

  anari::DataType objectType = ANARI_UNKNOWN;
  size_t objectIndex = 0;
  imported.root().child("meshRef")->getValueAsObjectIdx(&objectType, &objectIndex);
  REQUIRE(objectType == ANARI_GEOMETRY);
  REQUIRE(objectIndex == 42);

  const anari::math::float3 *importedPoints = nullptr;
  size_t numPoints = 0;
  imported.root().child("pointArray")->getValueAsArray(&importedPoints, &numPoints);
  REQUIRE(numPoints == 2);
  REQUIRE(importedPoints[0] == anari::math::float3(1.f, 2.f, 3.f));
  REQUIRE(importedPoints[1] == anari::math::float3(4.f, 5.f, 6.f));

  const auto importedXfm = settings->child("xfm")->getValueAs<anari::math::mat4>();
  REQUIRE(importedXfm[3][0] == Approx(7.f));
  REQUIRE(importedXfm[3][1] == Approx(8.f));
  REQUIRE(importedXfm[3][2] == Approx(9.f));

  std::filesystem::remove(outputPath);
}

SCENARIO("tsd::io::usdToDataTree best-effort imports arbitrary USD stages",
    "[DataTree][USD]")
{
  auto outputPath =
      (std::filesystem::temp_directory_path() / "tsd_usd_to_datatree_general.usda")
          .string();

  auto stage = pxr::UsdStage::CreateNew(outputPath);
  REQUIRE(stage);

  auto topA = stage->DefinePrim(pxr::SdfPath("/TopA"), pxr::TfToken("Xform"));
  auto topB = stage->DefinePrim(pxr::SdfPath("/TopB"), pxr::TfToken("Mesh"));
  auto child = stage->DefinePrim(pxr::SdfPath("/TopA/child"), pxr::TfToken("Mesh"));
  auto emptyChild =
      stage->DefinePrim(pxr::SdfPath("/TopA/emptyChild"), pxr::TfToken("Scope"));

  auto topALabel =
      topA.CreateAttribute(pxr::TfToken("label"), pxr::SdfValueTypeNames->String);
  REQUIRE(topALabel.Set(std::string("root node")));

  auto tokenAttr =
      topA.CreateAttribute(pxr::TfToken("purpose"), pxr::SdfValueTypeNames->Token);
  REQUIRE(tokenAttr.Set(pxr::TfToken("guide")));

  auto tokenArrayAttr =
      topA.CreateAttribute(pxr::TfToken("tags"), pxr::SdfValueTypeNames->TokenArray);
  pxr::VtArray<pxr::TfToken> tags(3);
  tags[0] = pxr::TfToken("render");
  tags[1] = pxr::TfToken("proxy");
  tags[2] = pxr::TfToken("guide");
  REQUIRE(tokenArrayAttr.Set(tags));

  auto emptyTokenArrayAttr = topA.CreateAttribute(
      pxr::TfToken("emptyTags"), pxr::SdfValueTypeNames->TokenArray);
  pxr::VtArray<pxr::TfToken> emptyTags;
  REQUIRE(emptyTokenArrayAttr.Set(emptyTags));

  auto colorAttr =
      topA.CreateAttribute(pxr::TfToken("baseColor"), pxr::SdfValueTypeNames->Color3f);
  REQUIRE(colorAttr.Set(pxr::GfVec3f(0.1f, 0.2f, 0.3f)));

  auto texCoordAttr =
      topA.CreateAttribute(pxr::TfToken("uv"), pxr::SdfValueTypeNames->TexCoord2f);
  REQUIRE(texCoordAttr.Set(pxr::GfVec2f(0.25f, 0.75f)));

  auto collidingAttr =
      topA.CreateAttribute(pxr::TfToken("child"), pxr::SdfValueTypeNames->String);
  REQUIRE(collidingAttr.Set(std::string("name collision")));

  auto goodHandle =
      topA.CreateAttribute(pxr::TfToken("lightRef"), pxr::SdfValueTypeNames->UInt64);
  REQUIRE(goodHandle.Set(uint64_t(99)));
  goodHandle.SetCustomDataByKey(
      pxr::TfToken("tsd:anariObjectType"), pxr::VtValue(std::string("ANARI_LIGHT")));

  auto badHandle =
      topA.CreateAttribute(pxr::TfToken("badRef"), pxr::SdfValueTypeNames->UInt64);
  REQUIRE(badHandle.Set(uint64_t(123)));
  badHandle.SetCustomDataByKey(
      pxr::TfToken("tsd:anariObjectType"), pxr::VtValue(std::string("ANARI_BAD")));

  auto unsupported =
      topA.CreateAttribute(pxr::TfToken("asset"), pxr::SdfValueTypeNames->Asset);
  REQUIRE(unsupported.Set(pxr::SdfAssetPath("texture.exr")));

  auto childValue =
      child.CreateAttribute(pxr::TfToken("value"), pxr::SdfValueTypeNames->Float);
  REQUIRE(childValue.Set(3.5f));

  auto normalsAttr =
      child.CreateAttribute(pxr::TfToken("normals"), pxr::SdfValueTypeNames->Normal3fArray);
  pxr::VtArray<pxr::GfVec3f> normals(2);
  normals[0] = pxr::GfVec3f(1.f, 0.f, 0.f);
  normals[1] = pxr::GfVec3f(0.f, 1.f, 0.f);
  REQUIRE(normalsAttr.Set(normals));

  auto topBEnabled =
      topB.CreateAttribute(pxr::TfToken("enabled"), pxr::SdfValueTypeNames->Bool);
  REQUIRE(topBEnabled.Set(true));

  REQUIRE(stage->GetRootLayer()->Save());

  LoggingScope logging;
  tsd::core::DataTree imported;
  REQUIRE(tsd::io::usdToDataTree(outputPath.c_str(), imported));

  const auto *importedTopA = imported.root().child("TopA");
  REQUIRE(importedTopA != nullptr);
  REQUIRE(imported.root().child("TopB") != nullptr);
  REQUIRE(importedTopA->child("label")->getValueAs<std::string>() == "root node");
  REQUIRE(importedTopA->child("purpose")->getValueAs<std::string>() == "guide");
  const auto *importedTags = importedTopA->child("tags");
  REQUIRE(importedTags != nullptr);
  REQUIRE(importedTags->numChildren() == 3);
  REQUIRE(importedTags->child("0")->getValueAs<std::string>() == "render");
  REQUIRE(importedTags->child("1")->getValueAs<std::string>() == "proxy");
  REQUIRE(importedTags->child("2")->getValueAs<std::string>() == "guide");
  const auto *importedEmptyTags = importedTopA->child("emptyTags");
  REQUIRE(importedEmptyTags != nullptr);
  REQUIRE(importedEmptyTags->numChildren() == 0);
  REQUIRE(importedEmptyTags->empty());
  REQUIRE(importedTopA->child("baseColor")->getValueAs<anari::math::float3>()
      == anari::math::float3(0.1f, 0.2f, 0.3f));
  REQUIRE(importedTopA->child("uv")->getValueAs<anari::math::float2>()
      == anari::math::float2(0.25f, 0.75f));
  REQUIRE(importedTopA->child("child") != nullptr);
  REQUIRE(importedTopA->child("child")->child("value") != nullptr);
  REQUIRE(importedTopA->child("child")->child("value")->getValueAs<float>() == Approx(3.5f));
  const anari::math::float3 *importedNormals = nullptr;
  size_t numNormals = 0;
  importedTopA->child("child")->child("normals")->getValueAsArray(
      &importedNormals, &numNormals);
  REQUIRE(numNormals == 2);
  REQUIRE(importedNormals[0] == anari::math::float3(1.f, 0.f, 0.f));
  REQUIRE(importedNormals[1] == anari::math::float3(0.f, 1.f, 0.f));
  REQUIRE(importedTopA->child("child_1") != nullptr);
  REQUIRE(importedTopA->child("child_1")->getValueAs<std::string>() == "name collision");

  const auto *importedEmptyChild = importedTopA->child("emptyChild");
  REQUIRE(importedEmptyChild != nullptr);
  REQUIRE(importedEmptyChild->numChildren() == 0);
  REQUIRE(importedEmptyChild->empty());

  anari::DataType objectType = ANARI_UNKNOWN;
  size_t objectIndex = 0;
  importedTopA->child("lightRef")->getValueAsObjectIdx(&objectType, &objectIndex);
  REQUIRE(objectType == ANARI_LIGHT);
  REQUIRE(objectIndex == 99);

  REQUIRE(importedTopA->child("badRef") != nullptr);
  REQUIRE_FALSE(importedTopA->child("badRef")->holdsObjectIdx());
  REQUIRE(importedTopA->child("badRef")->getValueAs<uint64_t>() == 123);

  REQUIRE(importedTopA->child("asset") == nullptr);
  REQUIRE(imported.root().child("TopB")->child("enabled")->getValueAs<bool>());

  REQUIRE(logging.messages.size() == 2);
  const bool sawBadRef = logging.messages[0].find("badRef") != std::string::npos
      || logging.messages[1].find("badRef") != std::string::npos;
  const bool sawAsset = logging.messages[0].find("asset") != std::string::npos
      || logging.messages[1].find("asset") != std::string::npos;
  REQUIRE(sawBadRef);
  REQUIRE(sawAsset);

  std::filesystem::remove(outputPath);
}
