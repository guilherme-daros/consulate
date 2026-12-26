#ifndef CONSULATE_TIME_CHRONO_HPP
#define CONSULATE_TIME_CHRONO_HPP

// std::chrono durations, time points, clocks and literals. Include this instead of <chrono>.
//
// Since C++20 <chrono> also brings calendars, time zones and text formatting, and with them <format> and <sstream>:
// more than a second of compile time in every file. libstdc++ keeps the part used here in a header of its own. That
// header is internal, so it is named only here, and any other standard library gets the whole <chrono>. The types are
// the same either way.
#if __has_include(<bits/chrono.h>)
#include <bits/chrono.h>
#else
#include <chrono>
#endif

#endif
