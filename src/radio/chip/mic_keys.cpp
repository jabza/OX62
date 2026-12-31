#include "mic_keys.hpp"

#include <map>

namespace ox::chip {
std::string mic_key_name(uint32_t code) {
    // From OpenX6X00's src/radio_types.h.
    static const std::map<uint32_t, const char*> names{
        {0xc1, "spch"},      {0xc2, "tuner"},       {0xc4, "xfc"}, {0x84, "up"},      {0x04, "down"},
        {0x81, "vm"},        {0x82, "nw"},          {0x48, "f1"},  {0x44, "f2"},      {0xe1, "1"},
        {0xe2, "2"},         {0xe4, "3"},           {0x61, "4"},   {0x62, "5"},       {0x64, "6"},
        {0xa1, "7"},         {0xa2, "8"},           {0xa4, "9"},   {0x21, "dot"},     {0x22, "0"},
        {0x24, "ce"},        {0xe8, "mode"},        {0x68, "fil"}, {0xa8, "gene"},    {0x28, "f_inp"},
        {0x17, "0"},         {0x18, "3"},           {0x19, "4"},   {0x1a, "5"},       {0x1b, "6"},
        {0x1c, "7"},         {0x1d, "8"},           {0x1e, "9"},   {0x1f, "star"},    {0x13, "f3"},
        {0x14, "volume_up"}, {0x15, "volume_down"}, {0x16, "a_b"}, {0x12, "band_up"}, {0x11, "band_down"}};
    const auto it = names.find(code);
    return it == names.end() ? "" : it->second;
}
}  // namespace ox::chip
