#pragma once

#include <string_view>
#include <vector>
#include <span>
#include <optional>


struct SerialConfig
{
    unsigned int baud_rate;
    unsigned int stop_bits;
    unsigned int bits_per_byte;
    bool hardware_flow_ctrl;
};

enum class InputMode
{
    Hex,
    Escaped,
    Raw,
};

struct Arguments
{
    SerialConfig port_cfg =
    {
        .baud_rate = 0,
        .stop_bits = 1,
        .bits_per_byte = 8,
        .hardware_flow_ctrl = false,
    };
    std::vector<std::string_view> port_devs;
    InputMode input_mode = InputMode::Hex;
};

class ArgParserError : public std::exception
{
};

Arguments ParseArgs(std::span<char*> args_list);
void PrintHelp(FILE* stream, const char* prog_name);
