#pragma once

#include "Graphics.h"

#include <filesystem>

namespace RomGraphics
{

void WriteDds(const std::filesystem::path& _outputPath, const Atlas& _atlas, bool _overwrite);

} // namespace RomGraphics
