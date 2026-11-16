// Copyright 2026 The ChromiumOS Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "base/json/json_reader.h"

#include <cmath>
#include <optional>
#include <string>

#include "base/values.h"
#include "testing/gtest/include/gtest/gtest.h"

namespace base {
namespace {

TEST(JSONReaderRustTest, BasicTypesAndContainers) {
  std::optional<DictValue> dict = JSONReader::ReadDict(
      R"({"str": "hello", "int": 42, "float": 3.5, "bool": true, "null": null, "list": [1, 2]})",
      JSON_PARSE_RFC);
  ASSERT_TRUE(dict.has_value());
  ASSERT_NE(dict->FindString("str"), nullptr);
  EXPECT_EQ(*dict->FindString("str"), "hello");
  EXPECT_EQ(dict->FindInt("int"), 42);
  EXPECT_EQ(dict->FindDouble("float"), 3.5);
  EXPECT_EQ(dict->FindBool("bool"), true);
  EXPECT_NE(dict->Find("null"), nullptr);
  EXPECT_TRUE(dict->Find("null")->is_none());

  const ListValue* list = dict->FindList("list");
  ASSERT_NE(list, nullptr);
  ASSERT_EQ(list->size(), 2u);
  EXPECT_EQ((*list)[0].GetInt(), 1);
  EXPECT_EQ((*list)[1].GetInt(), 2);

  // Verify parse_negative_zero_as_int remains disabled (-0 parses as -0.0).
  std::optional<Value> neg_zero = JSONReader::Read("-0", JSON_PARSE_RFC);
  ASSERT_TRUE(neg_zero.has_value());
  ASSERT_TRUE(neg_zero->is_double());
  EXPECT_EQ(neg_zero->GetDouble(), 0.0);
  EXPECT_TRUE(std::signbit(neg_zero->GetDouble()));

  // Verify float_roundtrip remains enabled (without it, fast-path division
  // yields 1.0000000000000001e-23, 1 ULP off from 1e-23).
  std::optional<Value> exact_float = JSONReader::Read("1e-23", JSON_PARSE_RFC);
  ASSERT_TRUE(exact_float.has_value());
  ASSERT_TRUE(exact_float->is_double());
  EXPECT_EQ(exact_float->GetDouble(), 1e-23);
}

TEST(JSONReaderRustTest, ChromiumExtensionsAndBom) {
  std::optional<Value> val = JSONReader::Read(
      "\xEF\xBB\xBF"
      "{\n"
      "  // comment\n"
      "  \"key\": \"line1\nline2\\x21\\v\",\n"
      "  \"arr\": [1, 2,],\n"
      "}",
      JSON_PARSE_CHROMIUM_EXTENSIONS | JSON_ALLOW_TRAILING_COMMAS |
          JSON_ALLOW_VERT_TAB);
  ASSERT_TRUE(val.has_value());
  ASSERT_TRUE(val->is_dict());
  const std::string* str = val->GetDict().FindString("key");
  ASSERT_NE(str, nullptr);
  EXPECT_EQ(*str, "line1\nline2!\v");
}

TEST(JSONReaderRustTest, RecursionDepthAndErrorReporting) {
  EXPECT_TRUE(
      JSONReader::Read("true", JSON_PARSE_RFC, /*max_depth=*/1).has_value());
  EXPECT_FALSE(
      JSONReader::Read("[]", JSON_PARSE_RFC, /*max_depth=*/1).has_value());
  EXPECT_FALSE(
      JSONReader::Read("{}", JSON_PARSE_RFC, /*max_depth=*/1).has_value());
  EXPECT_TRUE(
      JSONReader::Read("[]", JSON_PARSE_RFC, /*max_depth=*/2).has_value());
  EXPECT_TRUE(
      JSONReader::Read("{}", JSON_PARSE_RFC, /*max_depth=*/2).has_value());
  EXPECT_FALSE(
      JSONReader::Read("[[]]", JSON_PARSE_RFC, /*max_depth=*/2).has_value());
  EXPECT_TRUE(
      JSONReader::Read("[[]]", JSON_PARSE_RFC, /*max_depth=*/3).has_value());

  JSONReader::Result err = JSONReader::ReadAndReturnValueWithError(
      "{\n  \"a\": \n}", JSON_PARSE_RFC);
  ASSERT_FALSE(err.has_value());
  EXPECT_EQ(err.error().line, 3);
  EXPECT_FALSE(err.error().message.empty());
}

}  // namespace
}  // namespace base

int main(int argc, char** argv) {
  testing::InitGoogleTest(&argc, argv);
  return RUN_ALL_TESTS();
}
