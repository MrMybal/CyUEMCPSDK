#pragma once
#include <filesystem>
// Deterministic fixtures made by our own code, never third-party sample assets.
void write_preview_fixtures(const std::filesystem::path& directory);
