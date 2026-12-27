#include <gtest/gtest.h>

#include <string>

#include "daemon/json_helpers.h"

using vibra::BuildErrorResponse;
using vibra::BuildMatchedResponse;
using vibra::BuildNoMatchResponse;
using vibra::JsonEscape;
using vibra::ParseShazamResponse;
using vibra::ShazamParseStatus;
using vibra::ShazamTrack;

TEST(JsonHelpersTest, EscapesJsonStringContent) {
  EXPECT_EQ(JsonEscape("line\n\"quoted\""), "line\\n\\\"quoted\\\"");
}

TEST(JsonHelpersTest, BuildsProtocolResponses) {
  const ShazamTrack track = {
      "Song", "Artist", "https://example/cover.jpg", "", "", false, 0, 0};

  EXPECT_EQ(BuildNoMatchResponse(), "{\"ok\":true,\"matched\":false}");
  EXPECT_EQ(BuildErrorResponse("network_timeout"),
            "{\"ok\":false,\"error\":\"network_timeout\"}");
  EXPECT_EQ(BuildMatchedResponse(track),
            "{\"ok\":true,\"matched\":true,\"title\":\"Song\","
            "\"artist\":\"Artist\","
            "\"artwork_url\":\"https://example/cover.jpg\"}");
}

TEST(JsonHelpersTest, BuildsErrorResponseWithHttpStatus) {
  EXPECT_EQ(BuildErrorResponse("rate_limited", 429),
            "{\"ok\":false,\"error\":\"rate_limited\",\"http_status\":429}");
  EXPECT_EQ(BuildErrorResponse("http_error", 403),
            "{\"ok\":false,\"error\":\"http_error\",\"http_status\":403}");
  EXPECT_EQ(BuildErrorResponse("http_error", 406),
            "{\"ok\":false,\"error\":\"http_error\",\"http_status\":406}");
}

TEST(JsonHelpersTest, BuildsErrorResponseWithoutHttpStatusWhenZero) {
  EXPECT_EQ(BuildErrorResponse("network_error", 0),
            "{\"ok\":false,\"error\":\"network_error\"}");
  EXPECT_EQ(BuildErrorResponse("fingerprint_failed"),
            "{\"ok\":false,\"error\":\"fingerprint_failed\"}");
}

TEST(JsonHelpersTest, ParsesMatchedShazamResponse) {
  const std::string response =
      R"({"track":{"title":"Song","subtitle":"Artist","images":{"coverart":"https://example/cover.jpg"}}})";

  const auto result = ParseShazamResponse(response);

  EXPECT_EQ(result.status, ShazamParseStatus::kMatched);
  EXPECT_EQ(result.track.title, "Song");
  EXPECT_EQ(result.track.artist, "Artist");
  EXPECT_EQ(result.track.artwork_url, "https://example/cover.jpg");
}

TEST(JsonHelpersTest, BuildsMatchedResponseWithDetails) {
  const ShazamTrack track = {"Song", "Artist", "", "The \"Album\"", "42",
                             true,   60.5,     -0.0079};

  EXPECT_EQ(BuildMatchedResponse(track),
            "{\"ok\":true,\"matched\":true,\"title\":\"Song\","
            "\"artist\":\"Artist\",\"artwork_url\":\"\","
            "\"album\":\"The \\\"Album\\\"\",\"apple_id\":\"42\","
            "\"offset_seconds\":60.500000,\"time_skew\":-0.007900}");
}

#ifdef VIBRA_HAVE_JSON_C
TEST(JsonHelpersTest, ParsesMatchDetails) {
  const auto result = ParseShazamResponse(
      R"({"matches":[{"offset":60.5,"timeskew":0.0079},{"offset":1,"timeskew":0}],)"
      R"("track":{"title":"Song","subtitle":"Artist",)"
      R"("hub":{"actions":[{"type":"uri","id":"7"},{"type":"applemusicplay","id":"42"}]},)"
      R"("sections":[{"type":"LYRICS"},{"metadata":[{"title":"Label","text":"L"},{"title":"Album","text":"A"}]}]}})");

  EXPECT_EQ(result.status, ShazamParseStatus::kMatched);
  EXPECT_EQ(result.track.album, "A");
  EXPECT_EQ(result.track.apple_id, "42");
  EXPECT_TRUE(result.track.has_timing);
  EXPECT_EQ(result.track.offset_seconds, 60.5);
  EXPECT_EQ(result.track.time_skew, 0.0079);
}

TEST(JsonHelpersTest, IgnoresMalformedMatchDetails) {
  const auto result = ParseShazamResponse(
      R"({"matches":[{"offset":"60"}],"track":{"title":"Song","subtitle":"Artist",)"
      R"("hub":{"actions":{}},"sections":[null,{"metadata":[null,{"title":3}]}]}})");

  EXPECT_EQ(result.status, ShazamParseStatus::kMatched);
  EXPECT_EQ(result.track.album, "");
  EXPECT_EQ(result.track.apple_id, "");
  EXPECT_TRUE(!result.track.has_timing);
}
#endif

TEST(JsonHelpersTest, ParsesMatchedResponseWithoutArtwork) {
  const auto result =
      ParseShazamResponse(R"({"track":{"title":"Song","subtitle":"Artist"}})");

  EXPECT_EQ(result.status, ShazamParseStatus::kMatched);
  EXPECT_EQ(result.track.title, "Song");
  EXPECT_EQ(result.track.artist, "Artist");
  EXPECT_EQ(result.track.artwork_url, "");
}

TEST(JsonHelpersTest, ParsesEmptyTrackAsMatch) {
  const auto result = ParseShazamResponse(R"({"track":{}})");

  EXPECT_EQ(result.status, ShazamParseStatus::kMatched);
  EXPECT_EQ(result.track.title, "");
  EXPECT_EQ(result.track.artist, "");
  EXPECT_EQ(result.track.artwork_url, "");
}

TEST(JsonHelpersTest, DecodesEscapedShazamMetadata) {
  const auto result = ParseShazamResponse(
      R"({"track":{"title":"AC\/DC\nLive","subtitle":"Caf\u00e9","images":{"coverart":"https:\/\/example\/cover.jpg"}}})");

  EXPECT_EQ(result.status, ShazamParseStatus::kMatched);
  EXPECT_EQ(result.track.title, "AC/DC\nLive");
  EXPECT_EQ(result.track.artist, std::string("Caf") + "\xC3\xA9");
  EXPECT_EQ(result.track.artwork_url, "https://example/cover.jpg");
}

TEST(JsonHelpersTest, DecodesControlEscapesInShazamMetadata) {
  const auto result = ParseShazamResponse(
      R"({"track":{"title":"tab\tcarriage\rback\bform\f","subtitle":"Artist"}})");

  EXPECT_EQ(result.status, ShazamParseStatus::kMatched);
  EXPECT_EQ(result.track.title, "tab\tcarriage\rback\bform\f");
}

TEST(JsonHelpersTest, DecodesSurrogatePairsInShazamMetadata) {
  const auto result =
      ParseShazamResponse(R"({"track":{"title":"Smile \uD83D\uDE00"}})");

  EXPECT_EQ(result.status, ShazamParseStatus::kMatched);
  EXPECT_EQ(result.track.title, std::string("Smile ") + "\xF0\x9F\x98\x80");
}

TEST(JsonHelpersTest, DistinguishesNoMatchAndParseError) {
  EXPECT_EQ(ParseShazamResponse(R"({"matches":[]})").status,
            ShazamParseStatus::kNoMatch);
  EXPECT_EQ(ParseShazamResponse("not-json").status,
            ShazamParseStatus::kParseError);
}
