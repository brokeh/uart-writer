#include <stdio.h>
#include <string.h>
#include <stdint.h>
#include <vector>
#include <array>
#include <string_view>
#include <memory>
#include <algorithm>
#include <cstring>
#include <variant>

#include <signal.h>
#include <fcntl.h>
#include <errno.h>
#include <termios.h>
#include <unistd.h>
#include <sys/time.h>
#include <sys/select.h>
#include <sys/file.h>
#include <poll.h>

#include "cmdline.h"

using namespace std::string_literals;

static volatile bool gs_quit = false;

speed_t BaudRateToEnum(unsigned int baud_rate)
{
    switch (baud_rate)
    {
        // standard POSIX baud rates
        case 50: return B50;
        case 75: return B75;
        case 110: return B110;
        case 134: return B134;
        case 150: return B150;
        case 200: return B200;
        case 300: return B300;
        case 600: return B600;
        case 1200: return B1200;
        case 1800: return B1800;
        case 2400: return B2400;
        case 4800: return B4800;
        case 9600: return B9600;
        case 19200: return B19200;
        case 38400: return B38400;

        // non-standard POSIX rates but widely supported
        #ifdef B57600
            case 57600: return B57600;
        #endif
        #ifdef B115200
            case 115200: return B115200;
        #endif
        #ifdef B230400
            case 230400: return B230400;
        #endif
        #ifdef B460800
            case 460800: return B460800;
        #endif
        #ifdef B500000
            case 500000: return B500000;
        #endif
        #ifdef B576000
            case 576000: return B576000;
        #endif
        #ifdef B921600
            case 921600: return B921600;
        #endif
        #ifdef B1000000
            case 1000000: return B1000000;
        #endif
        #ifdef B1152000
            case 1152000: return B1152000;
        #endif
        #ifdef B1500000
            case 1500000: return B1500000;
        #endif
        #ifdef B2000000
            case 2000000: return B2000000;
        #endif
        #ifdef B2500000
            case 2500000: return B2500000;
        #endif
        #ifdef B3000000
            case 3000000: return B3000000;
        #endif
        #ifdef B3500000
            case 3500000: return B3500000;
        #endif
        #ifdef B4000000
            case 4000000: return B4000000;
        #endif

        default: return B0;
    }
}

int OpenSerialPort(const char* name, SerialConfig cfg)
{
    // Good documentation in https://blog.mbedded.ninja/programming/operating-systems/linux/linux-serial-ports-using-c-cpp/

    // open
    int fd = open(name, O_WRONLY);
    if (fd < 0)
    {
        fprintf(stderr, "Error %i from open(%s): %s\n", errno, name, strerror(errno));
        if (errno == ENOENT)
        {
            fprintf(stderr, "Make sure the device exists at path: %s\n", name);
        }
        else if (errno == EACCES)
        {
            fprintf(stderr, "Make sure your user is a member of the 'dialout' group\n");
            fprintf(stderr, "sudo adduser $USER dialout\n");
        }
        return -1;
    }

    // Configure
    struct termios tty {0};
    if (tcgetattr(fd, &tty) != 0)
    {
        fprintf(stderr, "Error %i from tcgetattr(%s): %s\n", errno, name, strerror(errno));
        return -1;
    }

    auto baud_rate_enum = BaudRateToEnum(cfg.baud_rate);
    if (baud_rate_enum == B0)
    {
        fprintf(stderr, "Using non-standard baud rate %u for your platform may or may not work correctly\n", cfg.baud_rate);
        baud_rate_enum = cfg.baud_rate; // This works on some platforms
    }
    cfsetospeed(&tty, baud_rate_enum);

    if (cfg.stop_bits == 1)
    {
        tty.c_cflag &= ~CSTOPB;
    }
    else if (cfg.stop_bits == 2)
    {
        tty.c_cflag |= CSTOPB;
    }
    else
    {
        fprintf(stderr, "Bad number of stop bits: %i\n", cfg.stop_bits);
        return -1;
    }

    tty.c_cflag &= ~CSIZE;  // Clear all the size bits, then use one of the statements below
    switch (cfg.bits_per_byte)
    {
        case 5:
            tty.c_cflag |= CS5;
            break;

        case 6:
            tty.c_cflag |= CS6;
            break;

        case 7:
            tty.c_cflag |= CS7;
            break;

        case 8:
            tty.c_cflag |= CS8;
            break;

        default:
            fprintf(stderr, "Bad number of data bits per byte: %i\n", cfg.bits_per_byte);
            return -1;
    }

    if (cfg.hardware_flow_ctrl)
    {
        tty.c_cflag |= CRTSCTS;
    }
    else
    {
        tty.c_cflag &= ~CRTSCTS;
    }

    tty.c_cflag |= CLOCAL;  // Disable modem-specific signal lines such as carrier detect. Also prevents the getting a SIGHUP when a modem disconnect is detected
    tty.c_iflag &= ~(IXON | IXOFF | IXANY);  // Disable software flow control

    // TX config - not really used but configuring anyway
    tty.c_lflag &= ~ICANON;  // Send data immediately rather than waiting for a \n
    tty.c_lflag &= ~ECHO;  // Disable echo
    tty.c_lflag &= ~ECHOE;  // Disable erasure
    tty.c_lflag &= ~ECHONL;  // Disable new-line echo
    tty.c_oflag &= ~OPOST;  // Prevent special interpretation of output bytes (e.g. newline chars)
    tty.c_oflag &= ~ONLCR;  // Prevent conversion of newline to carriage return/line feed

    // Save tty settings
    if (tcsetattr(fd, TCSANOW, &tty) != 0)
    {
        fprintf(stderr, "Error %i from tcsetattr(%s): %s\n", errno, name, strerror(errno));
        return -1;
    }

    return fd;
}
timeval GetNowMicrosec()
{
    timeval now;
    gettimeofday(&now, nullptr);
    return now;
}

char NibbleToHexChar(uint8_t nibble)
{
    return nibble + (nibble < 10 ? '0' : 'a' - 10);
}

int8_t HexCharToNibble(unsigned char ch)
{
    if (ch >= '0' && ch <= '9')
        return ch - '0';
    
    unsigned char upper_ch = ch & ~0x20;
    if (upper_ch >= 'A' && upper_ch <= 'F')
        return upper_ch - 'A';

    return -1;
}

class StdinAttrMutator
{
public:
    StdinAttrMutator(std::function<void(termios&)> mutator)
    {
        termios tty {0};
        tcgetattr(STDIN_FILENO, &tty);
        m_orig_tty = tty;
        mutator(tty);
        tcsetattr(STDIN_FILENO, TCSANOW, &tty);

        m_orig_fcntl = fcntl(STDIN_FILENO, F_GETFL);
        fcntl(STDIN_FILENO, m_orig_fcntl | O_NONBLOCK);
    }

    ~StdinAttrMutator()
    {
        fcntl(STDIN_FILENO, m_orig_fcntl);
        tcsetattr(STDIN_FILENO, TCSANOW, &m_orig_tty);
    }

private:
    termios m_orig_tty {0};
    int m_orig_fcntl {0};
};


template<typename Fn>
void ReadStdinLoop(Fn&& handler)
{
    // A loop that polls stdin for contents rather than blocks in fgetc/fgets to allow Ctrl+C to still work nicely
    std::array<pollfd, 1> ufds = {
        pollfd {
            .fd = STDIN_FILENO,
            .events = POLLIN
        }
    };

    while (!gs_quit) [[likely]]
    {
        if (feof(stdin) || ferror(stdin))
            break;

        int poll_retval = poll(ufds.data(), ufds.size(), 1000);
        if (poll_retval == -1) [[unlikely]]
        {
            if (errno != EINTR)
                fprintf(stderr, "Error %i selecting fds: %s\n", errno, strerror(errno));
            continue;
        }
        if (poll_retval == 0)
            continue; // no data

        if (ufds[0].revents & POLLIN)
        {
            handler();
        }
    }
}


void WriteLoopHex(const std::vector<int>& port_fds)
{
    constexpr uint8_t NIBBLE_NOT_SET = 0xff;

    std::vector<uint8_t> bytes_buffer;
    uint8_t nibble_buffer = NIBBLE_NOT_SET;

    StdinAttrMutator stdin_mutator([](auto& tty) {
        tty.c_lflag &= ~ICANON;  // Send data immediately rather than waiting for a \n
        tty.c_lflag &= ~ECHO;  // Disable echo
        tty.c_lflag |= ECHOE;  // Disable erasure
        tty.c_lflag &= ~ECHONL;  // Disable new-line echo
    });
    ReadStdinLoop([&]() {
        int ch = fgetc(stdin);
        if (ch == EOF)
        {
            printf("reached EOF\n");
            return;
        }
        if (ch == '\n')
        {
            fputc('\n', stdout);
            if (!bytes_buffer.empty())
            {
                for (auto port_fd : port_fds)
                {
                    ssize_t rv = write(port_fd, bytes_buffer.data(), bytes_buffer.size());
                    if (rv < 0)
                        fprintf(stderr, "Error %i writing to fd %i: %s\n", errno, port_fd, strerror(errno));
                }
                bytes_buffer.clear();
            }
            fflush(stdout);
            nibble_buffer = NIBBLE_NOT_SET;
        }
        else if (ch == 0x7f/*DEL*/)
        {
            if (nibble_buffer != NIBBLE_NOT_SET)
            {
                nibble_buffer = NIBBLE_NOT_SET;
            }
            else if (!bytes_buffer.empty())
            {
                nibble_buffer = bytes_buffer.back() >> 4;
                bytes_buffer.pop_back();
                fputc('\b', stdout);
            }
            fputc('\b', stdout);
            fputc(' ', stdout);
            fputc('\b', stdout);
            fflush(stdout);
        }
        else
        {
            int8_t hex_val = HexCharToNibble(static_cast<unsigned char>(ch));
            if (hex_val < 0)
                return;
            fputc(ch, stdout);
            if (nibble_buffer == NIBBLE_NOT_SET)
            {
                nibble_buffer = static_cast<uint8_t>(hex_val);
            }
            else
            {
                bytes_buffer.push_back(nibble_buffer << 4 | static_cast<uint8_t>(hex_val));
                nibble_buffer = NIBBLE_NOT_SET;
                fputc(' ', stdout);
            }
            fflush(stdout);
        }
    });
}

template<size_t N>
std::variant<std::string_view, std::string> UnescapeString(const std::array<char, N>& escaped, size_t len)
{
    static std::array<char, N> unescaped;
    
    size_t decoded_len = 0;
    for (size_t i = 0; i < len;)
    {
        if (escaped[i] == '\\')
        {
            ++i;
            if (i >= len)
                return std::variant<std::string_view, std::string>(std::in_place_type<std::string>, "Incomplete escape sequence at and of input");
            switch (escaped[i++])
            {
                case 'a': unescaped[decoded_len++] = '\a'; break;
                case 'b': unescaped[decoded_len++] = '\b'; break;
                case 't': unescaped[decoded_len++] = '\t'; break;
                case 'n': unescaped[decoded_len++] = '\n'; break;
                case 'v': unescaped[decoded_len++] = '\v'; break;
                case 'f': unescaped[decoded_len++] = '\f'; break;
                case 'r': unescaped[decoded_len++] = '\r'; break;
                case '\\': unescaped[decoded_len++] = '\\'; break;
                case 'x':
                {
                    if (i + 2 > len)
                        return std::variant<std::string_view, std::string>(std::in_place_type<std::string>, "Incomplete \\x escape sequence at and of input");
                    int8_t nibble1 = HexCharToNibble(escaped[i]);
                    int8_t nibble2 = HexCharToNibble(escaped[i + 1]);
                    if (nibble1 < 0 || nibble2 < 0)
                        return std::variant<std::string_view, std::string>(std::in_place_type<std::string>, "Invalid hex escape sequence "s + std::string(&escaped[i - 2], 4));

                    unescaped[decoded_len++] = (nibble1 << 4) + nibble2;
                    i += 2;
                    break;
                }
                default:
                    return std::variant<std::string_view, std::string>(std::in_place_type<std::string>, "Unrecognised escape sequence \\"s + escaped[i - 1]);
            }
        }
        else
        {
            unescaped[decoded_len++] = escaped[i++];
        }
    }

    return std::string_view(unescaped.data(), decoded_len);
}

void WriteLoopEscaped(const std::vector<int>& port_fds)
{
    static std::array<char, 1024> read_buf;

    StdinAttrMutator stdin_mutator([](auto& tty) {
        tty.c_lflag |= ICANON;  // Send data immediately rather than waiting for a \n
        tty.c_lflag |= ECHO;  // Disable echo
        tty.c_lflag |= ECHOE;  // Disable erasure
        tty.c_lflag |= ECHONL;  // Disable new-line echo
    });

    ReadStdinLoop([&]() {
        if (fgets(read_buf.data(), read_buf.size(), stdin) == nullptr)
            return;

        size_t line_len = strnlen(read_buf.data(), read_buf.size());
        if (line_len > 0 && read_buf[line_len - 1] == '\n')
            --line_len;
        if (line_len > 0)
        {
            auto decoded_res = UnescapeString(read_buf, line_len);
            if (std::holds_alternative<std::string>(decoded_res))
            {
                fprintf(stderr, "Error decoding string: %s\n", std::get<std::string>(decoded_res).c_str());
            }
            else
            {
                auto decoded = std::get<std::string_view>(decoded_res);
                for (auto port_fd : port_fds)
                {
                    ssize_t rv = write(port_fd, decoded.data(), decoded.length());
                    if (rv < 0)
                        fprintf(stderr, "Error %i writing to fd %i: %s\n", errno, port_fd, strerror(errno));
                }
            }
        }
    });
}

void WriteLoopRaw(const std::vector<int>& port_fds)
{
    auto read_buf = std::make_unique<std::array<char, 1024>>();

    StdinAttrMutator stdin_mutator([](auto& tty) {
        tty.c_lflag |= ICANON;  // Send data immediately rather than waiting for a \n
        tty.c_lflag |= ECHO;  // Disable echo
        tty.c_lflag |= ECHOE;  // Disable erasure
        tty.c_lflag |= ECHONL;  // Disable new-line echo
    });

    ReadStdinLoop([&]() {
        if (fgets(read_buf->data(), read_buf->size(), stdin) == nullptr)
            return;

        size_t line_len = strnlen(read_buf->data(), read_buf->size());
        if (line_len > 1)
        {
            for (auto port_fd : port_fds)
            {
                ssize_t rv = write(port_fd, read_buf->data(), line_len - 1);
                if (rv < 0)
                    fprintf(stderr, "Error %i writing to fd %i: %s\n", errno, port_fd, strerror(errno));
            }
        }
    });
}

void SigIntHandler(int dummy)
{
    gs_quit = true;
}

int main(int argc, char* argv[])
{
    Arguments args;
    try
    {
        args = ParseArgs(std::span<char*>(argv, static_cast<size_t>(argc)));
    }
    catch (const ArgParserError& err)
    {
        fprintf(stderr, "%s\n", err.what());
        fprintf(stderr, "\n");
        PrintHelp(stderr, argv[0]);
        return -1;
    }

    signal(SIGINT, &SigIntHandler);

    std::vector<int> port_fds;
    for (const auto& port_dev : args.port_devs)
    {
        int fd = OpenSerialPort(port_dev.data(), args.port_cfg);
        if (fd == -1)
            return -1;
        fprintf(stderr, "Opened %s\n", port_dev.data());
        port_fds.push_back(fd);
    }
    port_fds.push_back(STDOUT_FILENO);  // TODO: remove

    if (port_fds.empty())
    {
        fprintf(stderr, "No serial ports specified to read from\n");
        return -2;
    }

    switch (args.input_mode)
    {
        case InputMode::Hex:
            WriteLoopHex(port_fds);
            break;

        case InputMode::Escaped:
            WriteLoopEscaped(port_fds);
            break;

        case InputMode::Raw:
            WriteLoopRaw(port_fds);
            break;
    }


    for (auto fd : port_fds)
    {
        close(fd);
    }

    return 0;
}
