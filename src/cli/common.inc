const wchar_t* model_name(std::uint16_t device_id) {
switch (device_id) {
case pseries::p104_100_device_id:
return L"P104-100";
case pseries::p104_101_device_id:
return L"P104-101";
default:
return L"Unsupported GPU";
}
}
const wchar_t* generation_name(pseries::LinkGeneration generation) {
switch (generation) {
case pseries::LinkGeneration::gen1:
return L"Gen1";
case pseries::LinkGeneration::gen2:
return L"Gen2";
case pseries::LinkGeneration::gen3:
return L"Gen3";
case pseries::LinkGeneration::gen4:
return L"Gen4";
case pseries::LinkGeneration::gen5:
return L"Gen5";
default:
return L"Unknown";
}
}
const wchar_t* training_state_name(pseries::LinkTrainingState state) {
switch (state) {
case pseries::LinkTrainingState::training:
return L"active";
case pseries::LinkTrainingState::stable:
return L"clear";
case pseries::LinkTrainingState::unknown:
default:
return L"unknown";
}
}
std::string narrow_text(const std::wstring& value) {
if (value.empty()) {
return {};
}
const int required = WideCharToMultiByte(
CP_UTF8, WC_ERR_INVALID_CHARS, value.data(),
static_cast<int>(value.size()), nullptr, 0, nullptr, nullptr);
if (required <= 0) {
return {};
}
std::string result(static_cast<std::size_t>(required), '\0');
const int written = WideCharToMultiByte(
CP_UTF8, WC_ERR_INVALID_CHARS, value.data(),
static_cast<int>(value.size()), result.data(), required, nullptr, nullptr);
if (written != required) {
return {};
}
return result;
}
int report_service_response(
const std::string& response,
bool include_link_width = true) {
if (response.rfind("OK ", 0) != 0) {
std::cerr << (response.rfind("ERR ", 0) == 0
? response
: "Unexpected P2UNLOCK service response: " + response) << '\n';
return 1;
}
std::cout << p2unlock::cli::service_status_message(
response, include_link_width);
return 0;
}
int report_service_error(const std::string& response) {
if (response.rfind("OK ", 0) == 0) {
return 0;
}
std::cerr << (response.rfind("ERR ", 0) == 0
? response
: "Unexpected P2UNLOCK service response: " + response) << '\n';
return 1;
}
int wait_for_gen2_service(bool service_required) {
constexpr std::uint64_t wait_timeout_ms = 180000;
constexpr DWORD wait_poll_ms = 100;
const auto deadline = GetTickCount64() + wait_timeout_ms;
for (;;) {
std::string response;
const auto sent =
pseries::platform::send_service_command("WAIT_GEN2", response);
if (!sent.has_value()) {
if (service_required) {
std::cerr << "Could not verify Gen2 readiness: "
<< sent.error().message << '\n';
return 1;
}
return 0;
}
if (response.rfind("ERR unknown-command", 0) == 0) {
if (!service_required) {
return 0;
}
g_action_verification_pending = true;
std::cerr << "The installed P2UNLOCK service cannot verify Gen2 readiness; "
"update the service before claiming a stable Gen2 link.\n";
return 1;
}
if (pseries::platform::detail::should_retry_gen2_readiness(response)) {
if (GetTickCount64() >= deadline) {
std::cerr << "Timed out waiting for the saved Gen2 profile to stabilize.";
if (response.rfind("ERR gen2-apply-failed:", 0) == 0) {
std::cerr << " Last service error: " << response;
}
std::cerr << '\n';
return 1;
}
Sleep(wait_poll_ms);
continue;
}
if (response.rfind("ERR ", 0) == 0) {
return report_service_response(response);
}
if (pseries::platform::detail::gen2_readiness_is_confirmed(response)) {
const auto confirmed_method =
p2unlock::cli::gen2_method_from_readiness_response(response);
if (confirmed_method != p2unlock::cli::Gen2Method::unknown) {
g_gen2_method = confirmed_method;
}
g_method2_gen2_confirmed = true;
g_action_verification_pending = false;
return 0;
}
if (response == "OK gen2=not-configured") {
if (service_required) {
g_action_verification_pending = true;
std::cerr << "Gen2 is not configured; no stable Gen2 link was confirmed.\n";
return 1;
}
return 0;
}
std::cerr << "Unexpected Gen2 readiness response: " << response << '\n';
return 1;
}
}
std::wstring bdf_text(const pseries::PciBdf& bdf) {
std::wostringstream stream;
stream << std::hex << std::uppercase << std::setfill(L'0')
<< std::setw(4) << bdf.domain << L":"
<< std::setw(2) << static_cast<unsigned>(bdf.bus) << L":"
<< std::setw(2) << static_cast<unsigned>(bdf.device) << L"."
<< std::setw(1) << static_cast<unsigned>(bdf.function);
return stream.str();
}
void print_help() {
std::wcout
<< L"P2UNLOCK - NVIDIA P104 PCIe utility\n\n"
<< L"Usage: P2UNLOCK.exe <command> [value]\n\n"
<< L"Commands:\n"
<< L"  install       install to Program Files and start the service\n"
<< L"  width 8|16    request PCIe link width x8 or x16\n"
<< L"  gen 2         apply Gen2 once, then monitor and recover on downshift\n"
<< L"  status        show the profile and read-only PCIe link details\n"
<< L"  bw            run a CUDA bandwidth test\n"
<< L"  uninstall     remove the service, profile, and installed files\n\n"
<< L"Notes:\n"
<< L"  Run from an Administrator terminal with Secure Boot disabled.\n"
<< L"  Method 2 monitors read-only while Gen2 is stable and recovers on downshift.\n"
<< L"  Restart Windows after uninstalling to return to stock.\n";
}
void print_link_inspection(
const wchar_t* label,
const pseries::PciBdf& bdf,
const pseries::platform::PciLinkInspection& inspection) {
std::wcout << label << L" [" << std::hex << std::uppercase << std::setfill(L'0')
<< std::setw(4) << inspection.vendor_id << L":"
<< std::setw(4) << inspection.device_id << L"]"
<< L" BDF " << bdf_text(bdf) << std::dec << L"\n"
<< L"  Maximum capability: ";
if (inspection.link.maximum_generation.has_value() &&
inspection.link.maximum_width.has_value() &&
inspection.link.maximum_width->lanes != 0) {
std::wcout << generation_name(*inspection.link.maximum_generation)
<< L" x" << static_cast<unsigned>(inspection.link.maximum_width->lanes);
} else {
std::wcout << L"Unknown";
}
std::wcout << L"\n";
}
