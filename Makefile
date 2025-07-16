release:
	$(CXX) main.cpp cmdline.cpp -Wall -Werror -std=c++20 -O3 -o uart-writer

debug:
	$(CXX) main.cpp cmdline.cpp -Wall -Werror -std=c++20 -g -O0 -o uart-writer
