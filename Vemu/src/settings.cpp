#include "settings.h"

#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <fstream>

namespace vemu {

void Settings::load(const std::string &file)
{
    std::ifstream in(file);
    for (std::string line; std::getline(in, line);) {
        const size_t eq = line.find('=');
        if (eq == std::string::npos) continue;
        const std::string key = line.substr(0, eq), value = line.substr(eq + 1);
        const double number = std::atof(value.c_str());
        if (key == "card") card = value;
        else if (key == "protect_card") protectCard = value == "1";
        else if (key == "unit_card_speed") unitCardSpeed = value == "1";
        else if (key == "effects") effects = value == "1";
        else if (key == "audio" && !value.empty()) audio = value;
        else if (key == "latency") latency = (unsigned)std::max(64.0, std::min(16384.0, number));
        else if (key == "midi_port" && !value.empty()) port = value;
        else if (key == "cycles_per_instruction") cpi = std::max(0.1, std::min(10.0, number));
        else if (key == "volume") volume = std::max(0.0, std::min(4.0, number));
    }
}

bool Settings::save(const std::string &file) const
{
    std::error_code ec;
    std::filesystem::create_directories(std::filesystem::path(file).parent_path(), ec);
    std::ofstream out(file, std::ios::trunc);
    out << "card=" << card << "\nprotect_card=" << protectCard << "\nunit_card_speed=" << unitCardSpeed
        << "\neffects=" << effects << "\naudio=" << audio << "\nlatency=" << latency << "\nmidi_port=" << port
        << "\ncycles_per_instruction=" << cpi << "\nvolume=" << volume << "\n";
    return out.good();
}

} // namespace vemu
