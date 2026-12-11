// =============================================================================
//  profile_io.h : profiles as JSON files (profiles/<name>.json next to the exe).
//
//  The file name is the profile name. Missing settings keep their default, so
//  a profile can be as short as {"bindings": [...]}. // comments are allowed.
// =============================================================================
#pragma once

#include <filesystem>
#include <string>
#include <vector>
#include "profile.h"

struct ProfileDoc {
  std::string  name = "Default";
  std::string  paddle_names[cfg::PADDLE_COUNT];  // GUI labels, e.g. "Jump"
  cfg::Profile p;
};

ProfileDoc default_profile_doc();

// Parse / produce the JSON text. `warnings` collects recoverable problems
// (unknown key names, values clamped to range); `error` is set when the text
// cannot be used at all.
bool profile_from_json(const std::string& text, ProfileDoc& out,
                       std::vector<std::string>& warnings, std::string& error);
std::string profile_to_json(const ProfileDoc& d);

bool load_profile_file(const std::filesystem::path& file, ProfileDoc& out,
                       std::vector<std::string>& warnings, std::string& error);
// Writes atomically (temp file + rename), so a crash never leaves half a file.
bool save_profile_file(const std::filesystem::path& file, const ProfileDoc& d, std::string& error);

// Reference of every key, mouse and target name (written next to the profiles).
std::string names_reference();

// Shared helpers for the JSON readers.
bool read_text_file(const std::filesystem::path& file, std::string& text, std::string& error);
bool write_text_file(const std::filesystem::path& file, const std::string& text, std::string& error);
