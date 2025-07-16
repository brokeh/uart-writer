# UART data writer
A basic tool to write data in a few different formats to UART/serial ports on any UNIX/Linux machine.


## Compiling
This requires `make` and either `g++` or `clang++` to be installed. There are no dependency libraries and it should be compatible with any UNIX and Linux based system.
The only requirement is that the compiler version supports C++20 (g++ >= 11.4.0, clang++ >= 14.0).

Simply
```shell
make
```


## Usage
```
uart-writer [options] port [port [...]]

Where options are:
   -b, --baud          Baud Rate
   -s, --stop-bits     Number of stop bits (1 or 2) [Default: 1]
   -d, --data-bits     Number of data bits per byte (5, 6, 7 or 8) [Default: 8]
   -f, --hw-flow-ctrl  Hardware flow control (0/1 or on/off) [Default: off]
   -i, --input         Data input mode (hex, escaped, raw) [Default: hex]

Example: 
   uart-writer --baud 57600 /dev/serial0
```

For example
```shell
uart-writer --baud 57600 --input hex /dev/serial0
```
