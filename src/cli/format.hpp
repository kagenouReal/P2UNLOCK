#pragma once

#include <algorithm>
#include <array>
#include <iomanip>
#include <sstream>
#include <string>
#include <string_view>

namespace p2unlock::cli {
enum class ActionDisposition {
completed,
running_unverified,
failed,
};
enum class ActionKind {
gen2,
width,
bandwidth,
install,
uninstall,
};
enum class Gen2Method {
unknown,
method1,
method2,
service,
};
[[nodiscard]] inline Gen2Method gen2_method_from_readiness_response(
std::string_view response) {
std::istringstream fields{std::string(response)};
std::string field;
while (fields >> field) {
if (field == "method=method1") {
return Gen2Method::method1;
}
if (field == "method=method2") {
return Gen2Method::method2;
}
}
return Gen2Method::unknown;
}
[[nodiscard]] constexpr std::string_view action_progress_message(
ActionKind action) noexcept {
switch (action) {
case ActionKind::gen2:
return "Applying Gen2; waiting for a stable link...";
case ActionKind::install:
return "Starting service; checking the saved PCIe profile...";
case ActionKind::width:
case ActionKind::bandwidth:
case ActionKind::uninstall:
return {};
}
return {};
}
[[nodiscard]] inline std::string status_field_label(std::string key) {
if (key == "service") return "P2UNLOCK service";
if (key == "declared") return "Declared width";
if (key == "negotiated") return "Negotiated width";
if (key == "requested_width") return "Requested width";
if (key == "device_to_host_mib_s") return "Device to host bandwidth (MiB/s)";
if (key == "host_to_device_mib_s") return "Host to device bandwidth (MiB/s)";
if (key == "device_to_device_mib_s") return "Device to device bandwidth (MiB/s)";
if (key == "gpu_bdf") return "GPU location";
if (key == "gpu_id") return "GPU ID";
if (key == "gpu_generation") return "Active link generation";
if (key == "gpu_width") return "Active link width";
if (key == "gpu_max_generation") return "GPU maximum generation";
if (key == "gpu_max_width") return "GPU maximum width";
if (key == "gpu_training") return "GPU link training";
if (key == "upstream_bdf") return "Upstream bridge location";
if (key == "upstream_id") return "Upstream bridge ID";
if (key == "upstream_generation") return "Upstream current generation";
if (key == "upstream_width") return "Upstream negotiated width";
if (key == "bridge_generation") return "Upstream current generation";
if (key == "bridge_width") return "Upstream negotiated width";
if (key == "upstream_max_generation") return "Upstream maximum generation";
if (key == "upstream_max_width") return "Upstream maximum width";
if (key == "upstream_training") return "Upstream link training";
std::replace(key.begin(), key.end(), '_', ' ');
bool capitalize = true;
for (auto& character : key) {
if (capitalize && character >= 'a' && character <= 'z') {
character = static_cast<char>(character - 'a' + 'A');
}
capitalize = character == ' ';
}
return key;
}
[[nodiscard]] inline std::string service_status_message(
std::string_view response,
bool include_link_width = true) {
if (response.rfind("OK ", 0) != 0) {
return std::string(response) + '\n';
}
const bool has_detailed_links =
response.find("gpu_") != std::string_view::npos;
std::istringstream fields(std::string(response.substr(3)));
std::ostringstream message;
std::string field;
bool first_field = true;
while (fields >> field) {
const auto separator = field.find('=');
if (separator == std::string::npos) {
if (first_field) {
message << "Result: " << field << '\n';
}
first_field = false;
continue;
}
const std::string key = field.substr(0, separator);
std::string value = field.substr(separator + 1);
if (!include_link_width &&
(key == "link_width" || key == "declared" || key == "negotiated" ||
key == "requested_width" || key == "gpu_width" ||
key == "gpu_max_width" || key == "upstream_width" ||
key == "upstream_max_width" || key == "bridge_width")) {
first_field = false;
continue;
}
if (key == "execution") {
if (value == "monitoring") {
message << "Method 2: Active - read-only monitoring.\n";
} else if (value == "reapplying") {
message << "Method 2: Gen2 downshift confirmed.\n"
<< "Method 2: Reapplying Gen2...\n";
} else if (value == "awaiting_gen2") {
message << "Method 2: Reapplying Gen2; waiting for stable Gen2.\n";
} else if (value == "recovery_success") {
message << "Method 2: Recovery successful.\n"
<< "Method 2: Read-only monitoring resumed.\n";
} else if (value == "recovery_failed") {
message << "Method 2: Protected recovery failed.\n";
}
first_field = false;
continue;
}
if (key == "method1") {
message << (value == "passed"
? "Method 1: Gen2 applied successfully.\n"
: "Method 1: Initial Gen2 probe did not pass.\n");
first_field = false;
continue;
}
if (key == "status") {
message << "Status: "
<< (value == "gen2-stable" ? "Gen2 stable." : "Link status is not stable.")
<< '\n';
first_field = false;
continue;
}
if (key == "link_width") {
first_field = false;
continue;
}
if (key == "gpu_generation" || key == "upstream_generation" ||
key == "bridge_generation" || key == "gpu_max_generation" ||
key == "upstream_max_generation") {
value = value == "1" ? "Gen1" :
value == "2" ? "Gen2" :
value == "3" ? "Gen3" :
value == "4" ? "Gen4" :
value == "5" ? "Gen5" :
value == "0" ? "unknown" : value;
}
if (key.rfind("method2", 0) == 0) {
first_field = false;
continue;
}
if (has_detailed_links &&
(key == "declared" || key == "negotiated")) {
first_field = false;
continue;
}
if ((key == "declared" || key == "negotiated" ||
key == "requested_width" || key == "gpu_width" ||
key == "gpu_max_width" || key == "upstream_width" ||
key == "upstream_max_width") &&
!value.empty() && value != "unknown") {
value = "x" + value;
}
message << status_field_label(key) << ": " << value << '\n';
first_field = false;
}
if (message.str().empty()) {
return "Status retrieved.\n";
}
return message.str();
}
[[nodiscard]] inline std::string bandwidth_result_message(
double device_to_host,
double host_to_device,
double device_to_device) {
std::ostringstream message;
message << "CUDA bandwidth: device-to-host "
<< std::fixed << std::setprecision(2) << device_to_host
<< " MiB/s; host-to-device " << host_to_device
<< " MiB/s; device-to-device " << device_to_device
<< " MiB/s.";
return message.str();
}
[[nodiscard]] inline std::string action_result_message(
ActionKind action,
ActionDisposition disposition,
unsigned lanes = 0,
Gen2Method method = Gen2Method::unknown) {
if (action == ActionKind::width) {
const std::string width = "PCIe width x" + std::to_string(lanes);
switch (disposition) {
case ActionDisposition::completed:
return width + " set successfully.";
case ActionDisposition::running_unverified:
return width + " set; link verification is still in progress.";
case ActionDisposition::failed:
return "Could not set " + width + ".";
}
}
switch (action) {
case ActionKind::gen2:
if (disposition == ActionDisposition::running_unverified) {
return "Gen2 is still being applied; stability is not confirmed.";
}
if (disposition == ActionDisposition::failed) {
return "Could not enable Gen2.";
}
switch (method) {
case Gen2Method::method1:
return "Gen2 is stable (Method 1).";
case Gen2Method::method2:
return "Gen2 is stable (Method 2).";
case Gen2Method::service:
return "Gen2 is stable (service-managed).";
case Gen2Method::unknown:
return "Gen2 is enabled and stable.";
}
break;
case ActionKind::bandwidth:
return disposition == ActionDisposition::completed
? "CUDA bandwidth test completed."
: "CUDA bandwidth test failed.";
case ActionKind::install:
return disposition == ActionDisposition::completed
? "P2UNLOCK installed and service started."
: "P2UNLOCK installation failed.";
case ActionKind::uninstall:
return disposition == ActionDisposition::completed
? "P2UNLOCK uninstalled. Restart Windows to restore the stock Gen1 x4 link."
: "P2UNLOCK uninstallation failed.";
case ActionKind::width:
break;
}
return "Action failed.";
}
[[nodiscard]] inline std::string width_failure_message(
unsigned lanes,
std::string_view detail) {
std::string reason(detail);
if (reason.rfind("ERR ", 0) == 0) {
reason.erase(0, 4);
}
constexpr std::string_view prefixes[] = {
"Could not set the PCIe width: ",
"Could not set PCIe width: "};
for (const auto prefix : prefixes) {
if (reason.rfind(prefix, 0) == 0) {
reason.erase(0, prefix.size());
break;
}
}
for (const std::string_view method : {"Method 1 ", "Method 2 "}) {
std::size_t position = 0;
while ((position = reason.find(method, position)) != std::string::npos) {
reason.erase(position, method.size());
}
}
while (!reason.empty() && reason.front() == ' ') {
reason.erase(reason.begin());
}
while (!reason.empty() &&
(reason.back() == ' ' || reason.back() == '.')) {
reason.pop_back();
}
std::string message = "Could not set PCIe width x" +
std::to_string(lanes);
if (!reason.empty()) {
message += ": " + reason;
}
message += '.';
return message;
}
[[nodiscard]] constexpr bool width_action_requires_gen2_confirmation(
bool gen2_profile) noexcept {
return gen2_profile;
}
[[nodiscard]] constexpr bool install_requires_gen2_confirmation(
bool gen2_profile) noexcept {
return gen2_profile;
}
[[nodiscard]] constexpr ActionDisposition action_disposition(
int exit_code,
bool verification_pending) noexcept {
if (exit_code != 0) {
return ActionDisposition::failed;
}
return verification_pending
? ActionDisposition::running_unverified
: ActionDisposition::completed;
}
[[nodiscard]] inline std::string width_action_message(
unsigned lanes,
ActionDisposition disposition) {
return action_result_message(
ActionKind::width, disposition, lanes);
}
[[nodiscard]] constexpr std::string_view gen2_action_message(
ActionDisposition disposition) noexcept {
switch (disposition) {
case ActionDisposition::completed:
return "Gen2 is enabled and stable.";
case ActionDisposition::running_unverified:
return "Gen2 is still being applied; stability is not confirmed.";
case ActionDisposition::failed:
return "Could not enable Gen2.";
}
return "Could not enable Gen2.";
}
}
namespace p2unlock::cli {
[[nodiscard]] constexpr std::array<std::wstring_view, 5>
dashboard_header_lines() noexcept {
return {
L"P2UNLOCK",
L"OVERVIEW     STATUS     GEN2     WIDTH     BANDWIDTH     SERVICE",
L"READY  No hardware scan runs until you choose Status.",
L"PCIe Unlock Tools",
L"Copyright (c) KagenouReal"};
}
}
