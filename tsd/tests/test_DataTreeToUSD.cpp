// Copyright 2026 NVIDIA Corporation
// SPDX-License-Identifier: Apache-2.0

#include "catch.hpp"

#include "tsd/core/DataTree.hpp"
#include "tsd/core/Logging.hpp"
#include "tsd/io/serialization.hpp"

#include <anari/anari_cpp/ext/linalg.h>

#include <pxr/base/gf/matrix4d.h>
#include <pxr/base/gf/vec3f.h>
#include <pxr/base/vt/value.h>
#include <pxr/usd/sdf/path.h>
#include <pxr/usd/sdf/types.h>
#include <pxr/usd/usd/attribute.h>
#include <pxr/usd/usd/stage.h>
#include <pxr/usd/usd/prim.h>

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

SCENARIO("tsd::io::dataTreeToUSD converts DataTree nodes to a USD stage",
    "[DataTree][USD]")
{
  tsd::core::DataTree tree;

  tree.root()["settings"]["name"] = std::string("demo");
  tree.root()["settings"]["samples"] = int32_t(8);
  tree.root()["enabled"] = true;
  tree.root()["meshRef"].setValueObject(ANARI_GEOMETRY, 42);

  anari::math::float3 points[2] = {
      anari::math::float3(1.f, 2.f, 3.f),
      anari::math::float3(4.f, 5.f, 6.f)};
  tree.root()["pointArray"].setValueAsArray(ANARI_FLOAT32_VEC3, points, 2);

  anari::math::mat4 xfm = anari::math::identity;
  xfm[3][0] = 7.f;
  xfm[3][1] = 8.f;
  xfm[3][2] = 9.f;
  tree.root()["settings"]["xfm"].setValue(ANARI_FLOAT32_MAT4, &xfm);

  int unused = 0;
  tree.root()["unsupported"].setValue(ANARI_VOID_POINTER, &unused);

  tree.root()["bad name"]["leaf one"] = 1.f;
  tree.root()["bad-name"]["leaf-two"] = 2.f;
  tree.root()["attrs"]["a b"] = 10.f;
  tree.root()["attrs"]["a-b"] = 11.f;

  LoggingScope logging;
  auto outputPath =
      (std::filesystem::temp_directory_path() / "tsd_datatree_to_usd_test.usda")
          .string();
  tsd::io::dataTreeToUSD(tree, outputPath.c_str());
  auto stage = pxr::UsdStage::Open(outputPath);

  REQUIRE(stage);
  REQUIRE(stage->GetDefaultPrim());
  REQUIRE(stage->GetDefaultPrim().GetPath() == pxr::SdfPath("/DataTree"));

  auto settingsPrim = stage->GetPrimAtPath(pxr::SdfPath("/DataTree/settings"));
  REQUIRE(settingsPrim);

  auto nameAttr = settingsPrim.GetAttribute(pxr::TfToken("name"));
  REQUIRE(nameAttr);
  REQUIRE(nameAttr.GetTypeName() == pxr::SdfValueTypeNames->String);
  std::string nameValue;
  REQUIRE(nameAttr.Get(&nameValue));
  REQUIRE(nameValue == "demo");

  auto sampleAttr = settingsPrim.GetAttribute(pxr::TfToken("samples"));
  REQUIRE(sampleAttr);
  REQUIRE(sampleAttr.GetTypeName() == pxr::SdfValueTypeNames->Int);
  int32_t samples = 0;
  REQUIRE(sampleAttr.Get(&samples));
  REQUIRE(samples == 8);

  auto xfmAttr = settingsPrim.GetAttribute(pxr::TfToken("xfm"));
  REQUIRE(xfmAttr);
  REQUIRE(xfmAttr.GetTypeName() == pxr::SdfValueTypeNames->Matrix4d);
  pxr::GfMatrix4d usdXfm;
  REQUIRE(xfmAttr.Get(&usdXfm));
  REQUIRE(usdXfm[3][0] == Approx(7.f));
  REQUIRE(usdXfm[3][1] == Approx(8.f));
  REQUIRE(usdXfm[3][2] == Approx(9.f));

  auto enabledAttr =
      stage->GetPrimAtPath(pxr::SdfPath("/DataTree")).GetAttribute(pxr::TfToken("enabled"));
  REQUIRE(enabledAttr);
  bool enabled = false;
  REQUIRE(enabledAttr.Get(&enabled));
  REQUIRE(enabled);

  auto pointsAttr =
      stage->GetPrimAtPath(pxr::SdfPath("/DataTree")).GetAttribute(pxr::TfToken("pointArray"));
  REQUIRE(pointsAttr);
  REQUIRE(pointsAttr.GetTypeName() == pxr::SdfValueTypeNames->Float3Array);
  pxr::VtArray<pxr::GfVec3f> usdPoints;
  REQUIRE(pointsAttr.Get(&usdPoints));
  REQUIRE(usdPoints.size() == 2);
  REQUIRE(usdPoints[0] == pxr::GfVec3f(1.f, 2.f, 3.f));
  REQUIRE(usdPoints[1] == pxr::GfVec3f(4.f, 5.f, 6.f));

  auto objectAttr =
      stage->GetPrimAtPath(pxr::SdfPath("/DataTree")).GetAttribute(pxr::TfToken("meshRef"));
  REQUIRE(objectAttr);
  REQUIRE(objectAttr.GetTypeName() == pxr::SdfValueTypeNames->UInt64);
  uint64_t objectIndex = 0;
  REQUIRE(objectAttr.Get(&objectIndex));
  REQUIRE(objectIndex == 42);
  auto typeMetadata = objectAttr.GetCustomDataByKey(pxr::TfToken("tsd:anariObjectType"));
  REQUIRE(typeMetadata.IsHolding<std::string>());
  REQUIRE(typeMetadata.UncheckedGet<std::string>() == std::string("ANARI_GEOMETRY"));

  REQUIRE_FALSE(
      stage->GetPrimAtPath(pxr::SdfPath("/DataTree")).HasAttribute(pxr::TfToken("unsupported")));
  REQUIRE(logging.messages.size() == 1);
  REQUIRE(logging.messages[0].find("unsupported") != std::string::npos);
  REQUIRE(logging.messages[0].find("ANARI_VOID_POINTER") != std::string::npos);

  REQUIRE(stage->GetPrimAtPath(pxr::SdfPath("/DataTree/bad_name")));
  REQUIRE(stage->GetPrimAtPath(pxr::SdfPath("/DataTree/bad_name_1")));

  auto attrsPrim = stage->GetPrimAtPath(pxr::SdfPath("/DataTree/attrs"));
  REQUIRE(attrsPrim);
  REQUIRE(attrsPrim.HasAttribute(pxr::TfToken("a_b")));
  REQUIRE(attrsPrim.HasAttribute(pxr::TfToken("a_b_1")));

  std::filesystem::remove(outputPath);
}
