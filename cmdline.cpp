#include <stdio.h>
#include <string>
#include <stdexcept>
#include <cctype>
#include <algorithm>

#include "cmdline.h"


void PrintHelpAndExit(FILE* stream);


namespace
{
static const char* gs_program_name = "uart-logger";

template<typename T> const T& RawArg(const T& t) { return t; }
// const char* RawArg(const std::string& s) { return s.c_str(); }
const char* RawArg(const std::string_view& s) { return s.data(); }


template<typename... Ts>
std::string strprintf(std::string_view fmt, const Ts&... args)
{
    int size_s = std::snprintf(nullptr, 0, fmt.data(), RawArg(args)...);
    if (size_s <= 0)
        throw std::runtime_error("Error during formatting");
    auto size = static_cast<size_t>(size_s);
    std::string ret(size, '\0');
    std::snprintf(ret.data(), size + 1, fmt.data(), RawArg(args)...);
    return ret;
}
}


class ArgParserErrorImpl : public ArgParserError
{
public:
    template<typename... Ts>
    ArgParserErrorImpl(std::string_view what)
        : m_what(what)
    {
    }
    template<typename... Ts>
    ArgParserErrorImpl(std::string_view what_fmt, const Ts&... args)
        : m_what(strprintf(what_fmt, args...))
    {
    }

    const char* what() const noexcept override
    {
        return m_what.c_str();
    }

private:
    std::string m_what;
};

namespace
{
bool iequals(std::string_view a, std::string_view b)
{
    return std::equal(a.begin(), a.end(), b.begin(), b.end(), [](char a, char b)
    {
        return std::tolower(static_cast<unsigned char>(a)) == std::tolower(static_cast<unsigned char>(b));
    });
}

std::string replace_all(std::string s, std::string_view search, std::string_view replace)
{
    for (size_t pos = 0; ; pos += replace.length())
    {
        pos = s.find(search, pos);
        if (pos == std::string::npos)
            break;
        s.erase(pos, search.length());
        s.insert(pos, replace);
    }
    return s;
}

unsigned int ParseUint(std::string_view value)
{
    unsigned int result = 0;
    for (char ch : value)
    {
        if (ch < '0' || ch > '9')
            throw ArgParserErrorImpl("Invalid numerical value %s", value);
        result = result * 10  + (ch - '0');  //assume negative number
    }
    return result;
}

bool ParseBool(std::string_view value)
{
    if (value == "1" || iequals(value, "on") || iequals(value, "true"))
        return true;
    if (value == "0" || iequals(value, "off") || iequals(value, "false"))
        return false;
    throw ArgParserErrorImpl("Invalid on/off value %s", value);
}

InputMode ParseInputModeEnum(std::string_view value)
{
    if (iequals(value, "hex"))
        return InputMode::Hex;
    if (iequals(value, "escaped"))
        return InputMode::Escaped;
    if (iequals(value, "raw"))
        return InputMode::Raw;
    throw ArgParserErrorImpl("Invalid data input mode %s", value);
}

}

struct ArgsList
{
    char short_name;
    std::string_view long_name;
    std::string_view description;
    void (*parse)(std::string_view value, Arguments& args);
};

ArgsList ARGS_LIST[] = {
    { 'b', "baud", "Baud Rate", [](std::string_view value, Arguments& args) { args.port_cfg.baud_rate = ParseUint(value); }},
    { 's', "stop-bits", "Number of stop bits (1 or 2) [Default: 1]", [](std::string_view value, Arguments& args) { args.port_cfg.stop_bits = ParseUint(value); }},
    { 'd', "data-bits", "Number of data bits per byte (5, 6, 7 or 8) [Default: 8]", [](std::string_view value, Arguments& args) { args.port_cfg.bits_per_byte = ParseUint(value); }},
    { 'f', "hw-flow-ctrl", "Hardware flow control (0/1 or on/off) [Default: off]", [](std::string_view value, Arguments& args) { args.port_cfg.hardware_flow_ctrl = ParseBool(value); }},
    { 'i', "input", "Data input mode (hex, escaped, raw) [Default: hex]", [](std::string_view value, Arguments& args) { args.input_mode = ParseInputModeEnum(value); }},
};


Arguments ParseArgs(std::span<char*> args_list)
{
    Arguments parsed_args;
    if (!args_list.empty())
        gs_program_name = args_list[0];
    if (args_list.size() <= 1)
    {
        PrintHelpAndExit(stderr);
    }
    else if (args_list.size() == 2)
    {
        std::string_view arg = args_list[1];
        if (arg == "-h" || arg == "--help")
            PrintHelpAndExit(stdout);
    }

    for (size_t i = 1; i < args_list.size(); ++i)
    {
        std::string_view arg = args_list[i];
        if (arg.starts_with("-"))
        {
            bool handled = false;
            try
            {
                if (arg.length() == 2)
                {
                    for (const auto& handler : ARGS_LIST)
                    {
                        if (arg[1] == handler.short_name)
                        {
                            ++i;
                            if (i == args_list.size())
                                throw ArgParserErrorImpl("value expected");
                            handler.parse(args_list[i], parsed_args);
                            handled = true;
                            break;
                        }
                    }
                }
                else if (arg.length() > 2 && arg[1] == '-')
                {
                    for (const auto& handler : ARGS_LIST)
                    {
                        if (arg.substr(2) == handler.long_name)
                        {
                            ++i;
                            if (i == args_list.size())
                                throw ArgParserErrorImpl("value expected");
                            handler.parse(args_list[i], parsed_args);
                            handled = true;
                            break;
                        }
                    }
                }
            }
            catch (const ArgParserError& err)
            {
                throw ArgParserErrorImpl("%s for %s", err.what(), arg);
            }
            if (!handled)
                throw ArgParserErrorImpl("Unknown argument %s", arg);
        }
        else
        {
            parsed_args.port_devs.push_back(arg);
        }
    }

    if (parsed_args.port_cfg.baud_rate == 0)
        throw ArgParserErrorImpl("You must specify a baud rate with -b/--baud");

    return parsed_args;
}

void PrintHelp(FILE* stream, const char* prog_name)
{
    fprintf(stream, "Usage: \n");
    fprintf(stream, "   %s [options] port [port [...]]\n", prog_name);
    fprintf(stream, "\n");
    fprintf(stream, "Where options are:\n");
    for (const auto& handler : ARGS_LIST)
    {
        std::string desc = replace_all(std::string(handler.description), "\n", "\n                       ");
        fprintf(stream, "   -%c, --%-13s %s\n", handler.short_name, handler.long_name.data(), desc.c_str());
    }
    fprintf(stream, "\n");
    fprintf(stream, "Example: \n");
    fprintf(stream, "   %s --baud 57600 /dev/serial0\n", prog_name);
}

void PrintHelpAndExit(FILE* stream)
{
    PrintHelp(stream, gs_program_name);
    exit(-1000);
}
