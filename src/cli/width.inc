int run_width(const std::string& value) {
unsigned lanes = 0;
if (value == "8") {
lanes = 8;
} else if (value == "16") {
lanes = 16;
} else {
std::cerr << "Enter a PCIe width of 8 or 16 lanes.\n";
return 2;
}
const auto saved_profile = pseries::platform::load_p104_service_profile();
if (!saved_profile.has_value() &&
saved_profile.error().message != "No unlock profile is saved") {
std::cerr << "Could not read the saved PCIe profile: "
<< saved_profile.error().message << '\n';
return 1;
}
bool gen2_profile = false;
if (saved_profile.has_value()) {
const auto generation =
pseries::p104_profile_generation(saved_profile.get().profile);
gen2_profile = generation.has_value() &&
generation.get() == pseries::LinkGeneration::gen2;
}
const auto service_active = pseries::platform::p2unlock_service_is_active();
if (!service_active.has_value()) {
std::cerr << "Could not determine whether the P2UNLOCK service is active: "
<< service_active.error().message << '\n';
return 1;
}
if (service_active.get()) {
std::string response;
const auto sent =
pseries::platform::send_service_command("WIDTH " + value, response);
if (!sent.has_value()) {
std::cerr << "P2UNLOCK service is active, but the WIDTH command failed; "
"refusing to run a second local hardware controller: "
<< sent.error().message << '\n';
return 1;
}
if (response.rfind("OK ", 0) != 0) {
std::cerr << p2unlock::cli::width_failure_message(
lanes, response) << '\n';
return 1;
}
if (p2unlock::cli::width_action_requires_gen2_confirmation(gen2_profile)) {
g_action_verification_pending = true;
const int gen2_result = wait_for_gen2_service(true);
if (gen2_result != 0) {
return gen2_result;
}
}
std::cout << p2unlock::cli::action_result_message(
p2unlock::cli::ActionKind::width,
g_action_verification_pending
? p2unlock::cli::ActionDisposition::running_unverified
: p2unlock::cli::ActionDisposition::completed,
lanes) << '\n';
return 0;
}
if (!ensure_method2_service_stopped()) {
return 1;
}
const bool worker_was_running = method2_worker_running();
bool worker_method1_passed = false;
if (worker_was_running) {
const auto worker_mode =
pseries::platform::active_method1_passed();
if (!worker_mode.has_value()) {
std::cerr << "Could not safely determine the active Gen2 method: "
<< worker_mode.error().message << '\n';
return 1;
}
worker_method1_passed = worker_mode.get();
}
if (!stop_method2_worker()) {
return 1;
}
const auto save_gen2_width_profile = [lanes]() -> pseries::Result<void> {
const auto selected = pseries::make_p104_profile(
pseries::LinkGeneration::gen2, static_cast<std::uint8_t>(lanes));
if (!selected.has_value()) {
return pseries::Result<void>{{selected.error()}};
}
pseries::P104ServiceProfile profile{};
profile.profile = selected.get();
profile.driver_path =
narrow_text(pseries::platform::default_driver_path());
return pseries::platform::save_p104_service_profile(profile);
};
bool fallback_width_prepared = worker_was_running && gen2_profile;
auto applied = fallback_width_prepared
? pseries::platform::prepare_p104_width_for_method2(
static_cast<std::uint8_t>(lanes))
: pseries::platform::apply_p104_width(
static_cast<std::uint8_t>(lanes));
if (applied.has_value() && fallback_width_prepared) {
applied = save_gen2_width_profile();
}
if (!applied.has_value() && gen2_profile && !worker_was_running) {
const auto fallback_width =
pseries::platform::prepare_p104_width_for_method2(
static_cast<std::uint8_t>(lanes));
if (!fallback_width.has_value()) {
std::cerr << p2unlock::cli::width_failure_message(
lanes, fallback_width.error().message) << '\n';
return 1;
}
applied = save_gen2_width_profile();
if (!applied.has_value()) {
std::cerr << "Could not save the PCIe width profile: "
<< applied.error().message << '\n';
return 1;
}
fallback_width_prepared = true;
}
const bool restart_worker = worker_was_running || fallback_width_prepared;
if (!applied.has_value()) {
std::cerr << p2unlock::cli::width_failure_message(
lanes, applied.error().message) << '\n';
if (!restart_worker) {
return 1;
}
if (start_method2_worker(false, worker_method1_passed) != 0) {
return 1;
}
return 1;
}
const int scan_result = print_link_details(true, false);
bool gen2_stable_after_width = false;
if (gen2_profile) {
pseries::platform::P104HoldRequest probe{};
if (!build_hold_request(probe, 0)) {
if (restart_worker || gen2_profile) {
if (start_method2_worker(false, worker_method1_passed) != 0) {
std::cerr << "The width operation ended, but the background monitor "
"could not be resumed.\n";
}
}
return 1;
}
const auto stable =
pseries::platform::p104_gen2_stable(probe, 6000, 500);
gen2_stable_after_width = stable.has_value() && stable.get();
}
const bool method1_passed =
pseries::platform::detail::method1_mode_after_width_change(
worker_was_running,
worker_method1_passed,
gen2_profile,
gen2_stable_after_width);
if (gen2_profile && !gen2_stable_after_width) {
std::cout << "Gen2 was not confirmed stable after the width change; "
"the monitor will confirm a genuine downshift before recovery.\n";
}
const bool method2_needed = restart_worker || gen2_profile;
if (method2_needed &&
start_method2_worker(gen2_profile, method1_passed) != 0) {
return 1;
}
if (scan_result == 0) {
std::cout << p2unlock::cli::action_result_message(
p2unlock::cli::ActionKind::width,
g_action_verification_pending
? p2unlock::cli::ActionDisposition::running_unverified
: p2unlock::cli::ActionDisposition::completed,
lanes) << '\n';
}
return scan_result;
}
