int run_install() {
if (!g_action_progress_shown) {
std::cout << p2unlock::cli::action_progress_message(
p2unlock::cli::ActionKind::install) << '\n' << std::flush;
g_action_progress_shown = true;
}
if (!stop_method2_worker()) {
std::cerr << "Install cancelled: the Method 2 worker did not stop cleanly.\n";
return 1;
}
const auto stopped = pseries::platform::stop_p2unlock_service();
if (!stopped.has_value()) {
std::cerr << "Install failed. Could not stop the existing service: "
<< stopped.error().message << '\n';
return 1;
}
wchar_t path[MAX_PATH]{};
const auto length = GetModuleFileNameW(nullptr, path, MAX_PATH);
if (length == 0 || length == MAX_PATH) {
std::cerr << "Unable to locate the executable path.\n";
return 1;
}
const auto staged = pseries::platform::install_p2unlock_program_files(
std::wstring(path, length));
if (!staged.has_value()) {
std::cerr << "Install failed: " << staged.error().message << '\n';
return 1;
}
const auto installed = pseries::platform::install_p2unlock_service(
pseries::platform::installed_p2unlock_executable(),
pseries::platform::default_driver_path());
if (!installed.has_value()) {
std::cerr << "Install failed: " << installed.error().message << '\n';
return 1;
}
const auto previously_saved =
pseries::platform::load_p104_service_profile();
bool preserve_saved_gen2 = false;
if (previously_saved.has_value()) {
const auto saved_generation =
pseries::p104_profile_generation(previously_saved.get().profile);
preserve_saved_gen2 = saved_generation.has_value() &&
saved_generation.get() == pseries::LinkGeneration::gen2;
}
const auto current_profile = pseries::platform::detect_current_p104_profile();
bool gen2_target = preserve_saved_gen2;
if (!gen2_target && current_profile.has_value()) {
const auto generation =
pseries::p104_profile_generation(current_profile.get());
gen2_target = generation.has_value() &&
generation.get() == pseries::LinkGeneration::gen2;
}
if (!preserve_saved_gen2 && current_profile.has_value()) {
pseries::P104ServiceProfile profile{};
profile.profile = current_profile.get();
profile.driver_path =
narrow_text(pseries::platform::default_driver_path());
const auto saved = pseries::platform::save_p104_service_profile(profile);
if (!saved.has_value()) {
std::cerr << "Install failed. Could not save the current PCIe profile: "
<< saved.error().message << '\n';
return 1;
}
} else if (!preserve_saved_gen2 && previously_saved.has_value()) {
std::cerr << "Warning: could not read the current PCIe link; "
"keeping the previously saved service profile.\n";
} else if (!preserve_saved_gen2) {
std::cerr << "Warning: could not read the current PCIe link; "
"the service has no saved profile yet. Run Enable Gen2 "
"after the service starts.\n";
}
const auto started = pseries::platform::start_p2unlock_service();
if (!started.has_value()) {
std::cerr << "Service installed, but could not be started: "
<< started.error().message << '\n';
return 1;
}
if (p2unlock::cli::install_requires_gen2_confirmation(gen2_target) &&
wait_for_gen2_service(true) != 0) {
std::cerr << "The service is installed and running, but its Gen2 profile "
"did not become ready. Use status to inspect the current state.\n";
return 1;
}
std::cout << p2unlock::cli::action_result_message(
p2unlock::cli::ActionKind::install,
p2unlock::cli::ActionDisposition::completed) << '\n';
return 0;
}
int run_uninstall() {
if (!stop_method2_worker()) {
std::cerr << "Uninstall cancelled: the Method 2 worker did not stop cleanly.\n";
return 1;
}
const auto stopped = pseries::platform::stop_p2unlock_service();
if (!stopped.has_value()) {
std::cerr << "Uninstall failed. Could not stop the service: "
<< stopped.error().message << '\n';
return 1;
}
const DWORD journal_attributes = GetFileAttributesW(p104_journal_path);
if (journal_attributes != INVALID_FILE_ATTRIBUTES) {
const auto recovery_request = build_transaction_recovery_request();
if (!recovery_request.has_value()) {
std::cerr << "Uninstall stopped: the transaction journal exists, "
"but the PCIe recovery target could not be resolved: "
<< recovery_request.error().message << '\n';
return 1;
}
const auto recovered =
pseries::platform::reconcile_p104_journal(recovery_request.get());
if (!recovered.has_value()) {
std::cerr << "Uninstall stopped: the transaction journal could not "
"be safely reconciled: "
<< recovered.error().message << '\n';
return 1;
}
} else {
const DWORD journal_error = GetLastError();
if (journal_error != ERROR_FILE_NOT_FOUND &&
journal_error != ERROR_PATH_NOT_FOUND) {
std::cerr << "Uninstall stopped: could not inspect the transaction "
"journal (Windows error "
<< journal_error << ").\n";
return 1;
}
}
const auto removed = pseries::platform::uninstall_p2unlock_service();
if (!removed.has_value()) {
std::cerr << "Uninstall failed: " << removed.error().message << '\n';
return 1;
}
const auto profile_cleared = pseries::platform::clear_p104_service_profile();
const auto files_removed =
pseries::platform::uninstall_p2unlock_program_files();
if (!files_removed.has_value()) {
std::cerr << "Warning: could not remove the installed files: "
<< files_removed.error().message << '\n';
}
if (!profile_cleared.has_value()) {
std::cerr << "Warning: could not clear the saved profile: "
<< profile_cleared.error().message << '\n';
}
if (!files_removed.has_value() || !profile_cleared.has_value()) {
return 1;
}
std::cout << p2unlock::cli::action_result_message(
p2unlock::cli::ActionKind::uninstall,
p2unlock::cli::ActionDisposition::completed) << '\n';
return 0;
}
