#pragma once

#include "Analyzer.hpp"

#include <string>

std::string toJson(const std::string& test_name, const Evidence& e);
std::string toJUnit(const std::string& test_name, const Evidence& e);
std::string toText(const std::string& test_name, const Evidence& e);
