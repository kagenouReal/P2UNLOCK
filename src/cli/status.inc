int print_link_details(
bool worker_already_stopped = false,
bool show_details = true) {
const auto profile = pseries::platform::load_p104_service_profile();
const bool worker_was_running =
!worker_already_stopped && method2_worker_running();
bool worker_method1_passed = false;
if (worker_was_running) {
const auto worker_method =
pseries::platform::active_method1_passed(false);
if (!worker_method.has_value()) {
std::cerr << "Status scan cancelled; the background monitor could not be "
"verified for a safe pause/resume: "
<< worker_method.error().message << '\n';
return 1;
}
worker_method1_passed = worker_method.get();
if (!stop_method2_worker()) {
std::cerr << "Status scan cancelled; the background monitor did not stop cleanly.\n";
return 1;
}
}
const int scan_result = [&]() {
const auto driver = pseries::platform::default_driver_path();
const auto target = pseries::platform::resolve_p104_target_topology(driver);
if (!target.has_value()) {
std::cerr << "Scan failed: " << target.error().message << '\n';
return 1;
}
const auto loaded = pseries::platform::SeavoBackend::load(driver);
if (!loaded.has_value()) {
std::cerr << "Could not load the driver: " << loaded.error().message << '\n';
return 1;
}
const auto gpu = pseries::platform::inspect_pcie_link(
*loaded.get(), target.get().allocations, target.get().gpu_bdf);
const auto upstream = pseries::platform::inspect_pcie_link(
*loaded.get(), target.get().allocations, target.get().upstream_bdf);
const auto closed = loaded.get()->close();
if (!closed.has_value()) {
std::cerr << "Could not release the Seavo driver: "
<< closed.error().message << '\n';
return 1;
}
if (!gpu.has_value() || !upstream.has_value()) {
std::cerr << "Could not read the PCIe link status.\n";
return 1;
}
if (show_details) {
if (profile.has_value()) {
std::cout << "Profile: "
<< pseries::p104_profile_name(profile.get().profile) << '\n';
} else if (profile.error().message == "No unlock profile is saved") {
std::cout << "Profile: stock (none)\n";
} else {
std::cout << "Profile: unavailable (" << profile.error().message << ")\n";
}
std::wcout << L"Read-only PCIe scan; no PCIe settings were changed.\n"
<< L"GPU: " << model_name(target.get().gpu_device_id)
<< L" [" << std::hex << std::uppercase
<< target.get().gpu_vendor_id << L":"
<< target.get().gpu_device_id << std::dec << L"]\n";
std::wcout << L"Active link: "
<< generation_name(gpu.get().link.current_generation)
<< L" "
<< (gpu.get().link.negotiated_width.lanes != 0
? L"x" + std::to_wstring(gpu.get().link.negotiated_width.lanes)
: L"unknown")
<< L"; training: GPU "
<< training_state_name(gpu.get().link.training_state)
<< L", upstream "
<< training_state_name(upstream.get().link.training_state)
<< L"\n"
<< L"Upstream active link: "
<< generation_name(upstream.get().link.current_generation)
<< L" "
<< (upstream.get().link.negotiated_width.lanes != 0
? L"x" + std::to_wstring(upstream.get().link.negotiated_width.lanes)
: L"unknown")
<< L"; training: "
<< training_state_name(upstream.get().link.training_state)
<< L"\n";
print_link_inspection(
model_name(target.get().gpu_device_id), target.get().gpu_bdf, gpu.get());
print_link_inspection(
L"Upstream bridge", target.get().upstream_bdf, upstream.get());
}
return 0;
}();
if (worker_was_running) {
if (start_method2_worker(false, worker_method1_passed, true) != 0) {
std::cerr << "Live scan finished, but the Method 2 monitor could not be resumed.\n";
return 1;
}
}
return scan_result;
}
int run_status() {
const auto service_active = pseries::platform::p2unlock_service_is_active();
if (!service_active.has_value()) {
std::cerr << "Could not check P2UNLOCK service status: "
<< service_active.error().message << '\n';
return 1;
}
if (!service_active.get()) {
std::cout << "P2UNLOCK service: not active.\n";
return print_link_details();
}
std::string response;
const auto sent = pseries::platform::send_service_command("STATUS", response);
if (!sent.has_value()) {
std::cerr << "Could not read P2UNLOCK service status: "
<< sent.error().message << '\n';
return 1;
}
if (response == "ERR unknown-command") {
std::cerr << "The installed P2UNLOCK service does not support the read-only STATUS scan. "
"Update the service before using this status view.\n";
return 1;
}
std::cout << "Read-only PCIe scan; no PCIe settings were changed.\n";
return report_service_response(response);
}
