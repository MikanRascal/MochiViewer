// Reuse classic translated action/mention prefixes with a caller-provided resident label.
#pragma once
#include <string>
std::string localize_slapp_label(const std::string& url, const std::string& full_name);
