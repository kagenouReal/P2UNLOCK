#if defined(P2UNLOCK_GEN2_CORE_DECLARATIONS)
#include <cstddef>
#include <cstdint>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>

namespace pseries::platform::detail {
inline std::recursive_mutex& p104_hardware_writer_gate() noexcept {
static std::recursive_mutex gate;
return gate;
}

constexpr std::uint8_t gpu_link_control_2_write_width(
bool method2_recovery) noexcept {
return method2_recovery ? 1 : 2;
}

constexpr bool valid_gpu_link_control_2_snapshot_width(
std::uint8_t width) noexcept {
return width == 1 || width == 2;
}

constexpr bool is_method2_lnkctl2_byte_write(
bool gpu_config,
bool upstream_config,
std::uint32_t offset,
std::uint32_t gpu_link_control_2_offset,
std::uint32_t upstream_link_control_2_offset,
std::uint8_t width) noexcept {
const bool matches_gpu = gpu_config &&
gpu_link_control_2_offset != 0 &&
offset == gpu_link_control_2_offset;
const bool matches_upstream = upstream_config &&
upstream_link_control_2_offset != 0 &&
offset == upstream_link_control_2_offset;
return (matches_gpu || matches_upstream) &&
width == 1 &&
(offset & 0x03u) == 0;
}

constexpr bool may_defer_method2_lnkctl2_verification(
bool gpu_config,
bool upstream_config,
std::uint32_t offset,
std::uint32_t gpu_link_control_2_offset,
std::uint32_t upstream_link_control_2_offset,
std::uint8_t width,
std::uint32_t before,
std::uint32_t intended,
std::uint32_t observed) noexcept {
return is_method2_lnkctl2_byte_write(
gpu_config,
upstream_config,
offset,
gpu_link_control_2_offset,
upstream_link_control_2_offset,
width) &&
intended == 0x02u &&
observed == before;
}

constexpr bool method1_mode_after_width_change(
bool worker_was_running,
bool previous_method1_mode,
bool gen2_profile,
bool gen2_stable_after_width) noexcept {
if (!gen2_profile) {
return false;
}
return worker_was_running
? previous_method1_mode
: gen2_stable_after_width;
}

inline std::string method_policy_cache_key(
std::string_view serialized_profile,
std::string_view active_driver_fingerprint) {
std::string key(serialized_profile);
key += "|active-p104-driver=";
key += active_driver_fingerprint.empty()
? "identity-unavailable"
: std::string(active_driver_fingerprint);
return key;
}

constexpr bool method2_worker_identity_matches(
std::uint32_t status_process_id,
std::uint32_t active_process_id,
std::uint64_t status_process_token,
std::uint64_t active_process_token) noexcept {
return status_process_id != 0 &&
status_process_id == active_process_id &&
status_process_token != 0 &&
status_process_token == active_process_token;
}

constexpr bool method1_monitor_mode_from_status(
bool method1_passed,
std::string_view event) noexcept {
return method1_passed &&
(event == "monitoring" || event == "recovery_success");
}

enum class Gen2MonitorState {
not_started,
monitoring,
recovery_pending,
awaiting_gen2,
failed,
};

enum class Gen2MonitorAction {
none,
monitoring_started,
recovery_started,
recovery_confirmed,
recovery_failed,
};

struct Gen2MonitorSample {
bool readable{};
std::uint8_t gpu_speed{};
std::uint8_t upstream_speed{};
std::uint8_t gpu_width{};
std::uint8_t upstream_width{};
bool gpu_training{};
bool upstream_training{};
};

struct Gen2MonitorConfig {
std::uint64_t downshift_confirm_ms{250};
std::size_t downshift_min_samples{3};
std::uint64_t recovery_stable_ms{6000};
std::uint64_t maximum_sample_gap_ms{1000};
};

class Gen2Monitor final {
public:
explicit Gen2Monitor(Gen2MonitorConfig config = {}) noexcept
: config_(config) {
}

template <typename Recovery>
[[nodiscard]] Gen2MonitorAction start(
bool method1_passed,
std::uint64_t now_ms,
Recovery&& recovery) {
reset_windows();
if (method1_passed) {
state_ = Gen2MonitorState::monitoring;
return Gen2MonitorAction::monitoring_started;
}
state_ = Gen2MonitorState::recovery_pending;
return perform_recovery(now_ms, recovery);
}

template <typename Recovery>
[[nodiscard]] Gen2MonitorAction observe(
const Gen2MonitorSample& sample,
std::uint64_t now_ms,
Recovery&& recovery) {
if (state_ == Gen2MonitorState::monitoring) {
if (is_stable_speed(sample, 2)) {
reset_downshift_window();
return Gen2MonitorAction::none;
}
if (!is_stable_speed(sample, 1)) {
reset_downshift_window();
return Gen2MonitorAction::none;
}
if (!downshift_since_ms_.has_value()) {
downshift_since_ms_ = now_ms;
downshift_samples_ = 1;
} else {
if (!last_downshift_sample_ms_.has_value() ||
now_ms < *last_downshift_sample_ms_ ||
now_ms - *last_downshift_sample_ms_ >
config_.maximum_sample_gap_ms) {
downshift_since_ms_ = now_ms;
downshift_samples_ = 1;
} else {
++downshift_samples_;
}
}
last_downshift_sample_ms_ = now_ms;
if (downshift_samples_ >= config_.downshift_min_samples &&
now_ms >= *downshift_since_ms_ &&
now_ms - *downshift_since_ms_ >= config_.downshift_confirm_ms) {
state_ = Gen2MonitorState::recovery_pending;
reset_downshift_window();
return perform_recovery(now_ms, recovery);
}
return Gen2MonitorAction::none;
}
if (state_ != Gen2MonitorState::awaiting_gen2) {
return Gen2MonitorAction::none;
}
if (!is_stable_speed(sample, 2)) {
reset_recovery_window();
if (is_stable_speed(sample, 1)) {
state_ = Gen2MonitorState::recovery_pending;
return perform_recovery(now_ms, recovery);
}
return Gen2MonitorAction::none;
}
if (!recovery_since_ms_.has_value() ||
!last_recovery_sample_ms_.has_value() ||
now_ms < *last_recovery_sample_ms_ ||
now_ms - *last_recovery_sample_ms_ >
config_.maximum_sample_gap_ms) {
recovery_since_ms_ = now_ms;
last_recovery_sample_ms_ = now_ms;
return Gen2MonitorAction::none;
}
last_recovery_sample_ms_ = now_ms;
if (now_ms - *recovery_since_ms_ >= config_.recovery_stable_ms) {
state_ = Gen2MonitorState::monitoring;
reset_recovery_window();
return Gen2MonitorAction::recovery_confirmed;
}
return Gen2MonitorAction::none;
}

[[nodiscard]] Gen2MonitorAction complete_recovery(
bool succeeded,
std::uint64_t) noexcept {
if (state_ != Gen2MonitorState::recovery_pending) {
return Gen2MonitorAction::none;
}
reset_windows();
if (!succeeded) {
state_ = Gen2MonitorState::failed;
return Gen2MonitorAction::recovery_failed;
}
state_ = Gen2MonitorState::awaiting_gen2;
return Gen2MonitorAction::recovery_started;
}

[[nodiscard]] Gen2MonitorState state() const noexcept {
return state_;
}

private:
template <typename Recovery>
[[nodiscard]] Gen2MonitorAction perform_recovery(
std::uint64_t now_ms,
Recovery&& recovery) {
return complete_recovery(recovery(), now_ms);
}

[[nodiscard]] static bool is_stable_speed(
const Gen2MonitorSample& sample,
std::uint8_t speed) noexcept {
return sample.readable &&
sample.gpu_speed == speed &&
sample.upstream_speed == speed &&
sample.gpu_width != 0 &&
sample.gpu_width == sample.upstream_width &&
!sample.gpu_training &&
!sample.upstream_training;
}

void reset_downshift_window() noexcept {
downshift_since_ms_.reset();
downshift_samples_ = 0;
last_downshift_sample_ms_.reset();
}

void reset_recovery_window() noexcept {
recovery_since_ms_.reset();
last_recovery_sample_ms_.reset();
}

void reset_windows() noexcept {
reset_downshift_window();
reset_recovery_window();
}

Gen2MonitorConfig config_;
Gen2MonitorState state_{Gen2MonitorState::not_started};
std::optional<std::uint64_t> downshift_since_ms_;
std::optional<std::uint64_t> last_downshift_sample_ms_;
std::size_t downshift_samples_{0};
std::optional<std::uint64_t> recovery_since_ms_;
std::optional<std::uint64_t> last_recovery_sample_ms_;
};
}

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

namespace pseries::platform {
inline HANDLE open_method2_worker_process(DWORD process_id) noexcept {
return OpenProcess(
SYNCHRONIZE | PROCESS_QUERY_LIMITED_INFORMATION,
FALSE,
process_id);
}
}
#endif

#else
bool ensure_method2_service_stopped() {
const auto service_active = pseries::platform::p2unlock_service_is_active();
if (!service_active.has_value()) {
std::cerr << "Could not verify the P2UNLOCK service state; "
"refusing to start a local hardware controller: "
<< service_active.error().message << '\n';
return false;
}
if (service_active.get()) {
std::cerr << "The P2UNLOCK service is active and owns the hardware controller.\n"
<< "Stop the service before starting a local worker.\n"
<< "PowerShell (Administrator): Stop-Service -Name P2UNLOCK\n";
return false;
}
return true;
}
pseries::Result<pseries::platform::P104UnlockRequest>
build_transaction_recovery_request() {
const auto driver = pseries::platform::default_driver_path();
const auto target = pseries::platform::resolve_p104_target_topology(driver);
if (!target.has_value()) {
return pseries::Result<pseries::platform::P104UnlockRequest>{{
target.error()}};
}
pseries::platform::P104UnlockRequest request{};
request.driver_path = driver;
request.journal_path = p104_journal_path;
request.gpu_instance_id = target.get().gpu.instance_id;
request.gpu_bdf = target.get().gpu_bdf;
request.upstream_bdf = target.get().upstream_bdf;
request.gpu_vendor_id = target.get().gpu_vendor_id;
request.gpu_device_id = target.get().gpu_device_id;
request.upstream_vendor_id = target.get().upstream_vendor_id;
request.upstream_device_id = target.get().upstream_device_id;
request.allocations = target.get().allocations;
return pseries::Result<pseries::platform::P104UnlockRequest>{
std::move(request)};
}
bool build_hold_request(pseries::platform::P104HoldRequest& request,
std::uint32_t duration_ms) {
const auto driver = pseries::platform::default_driver_path();
const auto target = pseries::platform::resolve_p104_target_topology(driver);
if (!target.has_value()) {
std::cerr << "Hold failed: " << target.error().message << '\n';
return false;
}
request = pseries::platform::P104HoldRequest{};
request.driver_path = driver;
request.gpu_bdf = target.get().gpu_bdf;
request.upstream_bdf = target.get().upstream_bdf;
request.allocations = target.get().allocations;
request.duration_ms = duration_ms;
return true;
}
bool method2_worker_running() {
const HANDLE mutex = OpenMutexW(
SYNCHRONIZE, FALSE, method2_worker_mutex_name);
if (mutex != nullptr) {
CloseHandle(mutex);
return true;
}
const DWORD error = GetLastError();
if (error == ERROR_FILE_NOT_FOUND) {
return false;
}
std::cerr << "Unable to check the background monitor lock: "
<< error << '\n';
return true;
}
bool stop_method2_worker() {
const HANDLE mutex = OpenMutexW(
SYNCHRONIZE | MUTEX_MODIFY_STATE, FALSE, method2_worker_mutex_name);
if (mutex == nullptr) {
const DWORD error = GetLastError();
if (error == ERROR_FILE_NOT_FOUND) {
return true;
}
std::cerr << "Unable to check the background monitor: "
<< error << '\n';
return false;
}
const HANDLE stop_event = OpenEventW(
EVENT_MODIFY_STATE, FALSE, method2_worker_stop_name);
if (stop_event == nullptr || !SetEvent(stop_event)) {
const DWORD error = GetLastError();
if (stop_event != nullptr) {
CloseHandle(stop_event);
}
CloseHandle(mutex);
std::cerr << "Unable to stop the background monitor: "
<< error << '\n';
return false;
}
CloseHandle(stop_event);
const DWORD wait = WaitForSingleObject(
mutex, kMethod2WorkerStopTimeoutMs);
if (wait == WAIT_OBJECT_0 || wait == WAIT_ABANDONED) {
const bool released = ReleaseMutex(mutex) != FALSE;
CloseHandle(mutex);
if (!released) {
std::cerr << "Unable to release the Method 2 worker lock.\n";
}
return released;
}
CloseHandle(mutex);
std::cerr << "Timed out while waiting for the Method 2 worker to stop.\n";
return false;
}
int run_method2_worker(bool method1_passed, bool resume_monitor_only) {
if (!ensure_method2_service_stopped()) {
return 1;
}
const HANDLE stop_event = CreateEventW(
nullptr, TRUE, FALSE, method2_worker_stop_name);
if (stop_event == nullptr) {
std::cerr << "Unable to create the Method 2 stop event: "
<< GetLastError() << '\n';
return 1;
}
const HANDLE ready_event = CreateEventW(
nullptr, TRUE, FALSE, method2_worker_ready_name);
if (ready_event == nullptr) {
const DWORD error = GetLastError();
CloseHandle(stop_event);
std::cerr << "Unable to create the Method 2 ready event: "
<< error << '\n';
return 1;
}
SetLastError(ERROR_SUCCESS);
const HANDLE mutex = CreateMutexW(
nullptr, TRUE, method2_worker_mutex_name);
if (mutex == nullptr) {
const DWORD error = GetLastError();
CloseHandle(ready_event);
CloseHandle(stop_event);
std::cerr << "Unable to create the Method 2 worker lock: "
<< error << '\n';
return 1;
}
if (GetLastError() == ERROR_ALREADY_EXISTS) {
SetEvent(ready_event);
CloseHandle(mutex);
CloseHandle(ready_event);
CloseHandle(stop_event);
return 0;
}
std::uint8_t lanes = 8;
const auto saved_profile = pseries::platform::load_p104_service_profile();
if (saved_profile.has_value()) {
const auto saved_lanes =
pseries::p104_profile_lanes(saved_profile.get().profile);
if (!saved_lanes.has_value()) {
std::cerr << "Method 2 worker could not read the saved PCIe width: "
<< saved_lanes.error().message << '\n';
CloseHandle(mutex);
CloseHandle(ready_event);
CloseHandle(stop_event);
return 1;
}
lanes = saved_lanes.get();
} else if (saved_profile.error().message == "No unlock profile is saved") {
const auto current_profile =
pseries::platform::detect_current_p104_profile();
if (!current_profile.has_value()) {
std::cerr << "Method 2 worker could not detect the current PCIe width: "
<< current_profile.error().message << '\n';
CloseHandle(mutex);
CloseHandle(ready_event);
CloseHandle(stop_event);
return 1;
}
const auto current_lanes =
pseries::p104_profile_lanes(current_profile.get());
if (!current_lanes.has_value()) {
std::cerr << "Method 2 worker could not read the current PCIe width: "
<< current_lanes.error().message << '\n';
CloseHandle(mutex);
CloseHandle(ready_event);
CloseHandle(stop_event);
return 1;
}
lanes = current_lanes.get();
} else {
std::cerr << "Method 2 worker could not load the saved PCIe profile: "
<< saved_profile.error().message << '\n';
CloseHandle(mutex);
CloseHandle(ready_event);
CloseHandle(stop_event);
return 1;
}
if (!method1_passed && !resume_monitor_only) {
const auto width_applied =
pseries::platform::prepare_p104_width_for_method2(lanes);
if (!width_applied.has_value()) {
std::cerr << "Method 2 worker could not prepare PCIe width: "
<< width_applied.error().message << '\n';
CloseHandle(mutex);
CloseHandle(ready_event);
CloseHandle(stop_event);
return 1;
}
}
pseries::platform::P104HoldRequest hold{};
if (!build_hold_request(hold, 0)) {
CloseHandle(mutex);
CloseHandle(ready_event);
CloseHandle(stop_event);
return 1;
}
hold.method1_passed = method1_passed;
hold.resume_monitor_only = resume_monitor_only;
hold.monitor_status =
pseries::platform::make_p104_monitor_status_callback(method1_passed);
const HANDLE gen2_ready_event = OpenEventW(
EVENT_MODIFY_STATE, FALSE, method2_worker_gen2_ready_name);
if (gen2_ready_event == nullptr) {
const DWORD error = GetLastError();
CloseHandle(mutex);
CloseHandle(ready_event);
CloseHandle(stop_event);
std::cerr << "Unable to open the Gen2 verification event: "
<< error << '\n';
return 1;
}
hold.stop_requested = [stop_event] {
return WaitForSingleObject(stop_event, 0) == WAIT_OBJECT_0;
};
hold.progress = [ready_event, gen2_ready_event](const char* step) {
const std::string_view progress(step);
if (progress == "method2-monitoring" ||
progress == "method2-recovery-awaiting-gen2") {
SetEvent(ready_event);
} else if (progress == "method2-gen2-ready") {
SetEvent(gen2_ready_event);
} else if (progress == "method2-reapply-started") {
ResetEvent(gen2_ready_event);
}
};
const auto held = pseries::platform::hold_p104_gen2(hold);
if (!held.has_value()) {
std::cerr << "Method 2 worker could not establish Gen2: "
<< held.error().message << '\n';
CloseHandle(gen2_ready_event);
CloseHandle(mutex);
CloseHandle(ready_event);
CloseHandle(stop_event);
return 1;
}
CloseHandle(gen2_ready_event);
CloseHandle(mutex);
CloseHandle(ready_event);
CloseHandle(stop_event);
return 0;
}
int start_method2_worker(
bool verify_gen2, bool method1_passed, bool resume_monitor_only) {
const HANDLE existing = OpenMutexW(
SYNCHRONIZE, FALSE, method2_worker_mutex_name);
if (existing != nullptr) {
CloseHandle(existing);
if (verify_gen2) {
const HANDLE gen2_ready = OpenEventW(
SYNCHRONIZE, FALSE, method2_worker_gen2_ready_name);
if (gen2_ready != nullptr &&
WaitForSingleObject(gen2_ready, 0) == WAIT_OBJECT_0) {
g_method2_gen2_confirmed = true;
g_action_verification_pending = false;
CloseHandle(gen2_ready);
return 0;
}
if (gen2_ready != nullptr) {
CloseHandle(gen2_ready);
}
g_action_verification_pending = true;
return 0;
}
return 0;
}
const DWORD open_error = GetLastError();
if (open_error != ERROR_FILE_NOT_FOUND) {
std::cerr << "Unable to check the background monitor lock: "
<< open_error << '\n';
return 1;
}
const HANDLE gen2_ready_event = CreateEventW(
nullptr, TRUE, FALSE, method2_worker_gen2_ready_name);
if (gen2_ready_event == nullptr) {
std::cerr << "Unable to prepare Gen2 verification: "
<< GetLastError() << '\n';
return 1;
}
if (!ResetEvent(gen2_ready_event)) {
const DWORD error = GetLastError();
CloseHandle(gen2_ready_event);
std::cerr << "Unable to reset Gen2 verification: " << error << '\n';
return 1;
}
const HANDLE ready_event = CreateEventW(
nullptr, TRUE, FALSE, method2_worker_ready_name);
if (ready_event == nullptr || !ResetEvent(ready_event)) {
const DWORD error = GetLastError();
CloseHandle(gen2_ready_event);
if (ready_event != nullptr) {
CloseHandle(ready_event);
}
std::cerr << "Unable to prepare the Method 2 worker handshake: "
<< error << '\n';
return 1;
}
wchar_t executable[MAX_PATH]{};
const DWORD path_length =
GetModuleFileNameW(nullptr, executable, MAX_PATH);
if (path_length == 0 || path_length >= MAX_PATH) {
CloseHandle(ready_event);
CloseHandle(gen2_ready_event);
std::cerr << "Unable to locate the P2UNLOCK executable.\n";
return 1;
}
std::wstring command = L"\"" +
std::wstring(executable, path_length) + L"\" --method2-worker";
if (method1_passed) {
command += L" --method1-passed";
}
if (resume_monitor_only) {
command += L" --resume-monitor-only";
}
SECURITY_ATTRIBUTES pipe_security{};
pipe_security.nLength = sizeof(pipe_security);
pipe_security.bInheritHandle = TRUE;
HANDLE output_read = nullptr;
HANDLE output_write = nullptr;
if (!CreatePipe(&output_read, &output_write, &pipe_security, 0) ||
!SetHandleInformation(output_read, HANDLE_FLAG_INHERIT, 0)) {
const DWORD error = GetLastError();
if (output_read != nullptr) {
CloseHandle(output_read);
}
if (output_write != nullptr) {
CloseHandle(output_write);
}
CloseHandle(ready_event);
CloseHandle(gen2_ready_event);
std::cerr << "Unable to capture Method 2 startup errors: "
<< error << '\n';
return 1;
}
SIZE_T attribute_size = 0;
static_cast<void>(InitializeProcThreadAttributeList(
nullptr, 1, 0, &attribute_size));
std::vector<unsigned char> attribute_storage(attribute_size);
auto* attribute_list = reinterpret_cast<LPPROC_THREAD_ATTRIBUTE_LIST>(
attribute_storage.data());
bool attributes_ready = false;
DWORD attribute_error = ERROR_SUCCESS;
if (attribute_size != 0 &&
InitializeProcThreadAttributeList(
attribute_list, 1, 0, &attribute_size) != FALSE) {
HANDLE inherited_handles[] = {output_write};
attributes_ready =
UpdateProcThreadAttribute(
attribute_list,
0,
PROC_THREAD_ATTRIBUTE_HANDLE_LIST,
inherited_handles,
sizeof(inherited_handles),
nullptr,
nullptr) != FALSE;
if (!attributes_ready) {
attribute_error = GetLastError();
DeleteProcThreadAttributeList(attribute_list);
}
} else {
attribute_error = GetLastError();
}
if (!attributes_ready) {
CloseHandle(output_read);
CloseHandle(output_write);
CloseHandle(ready_event);
CloseHandle(gen2_ready_event);
std::cerr << "Unable to prepare the Method 2 worker handle list: "
<< attribute_error << '\n';
return 1;
}
STARTUPINFOEXW startup{};
startup.StartupInfo.cb = sizeof(startup);
startup.StartupInfo.dwFlags = STARTF_USESTDHANDLES;
startup.StartupInfo.hStdInput = nullptr;
startup.StartupInfo.hStdOutput = output_write;
startup.StartupInfo.hStdError = output_write;
startup.lpAttributeList = attribute_list;
PROCESS_INFORMATION process{};
const BOOL created = CreateProcessW(
executable,
command.data(),
nullptr,
nullptr,
TRUE,
EXTENDED_STARTUPINFO_PRESENT | CREATE_NO_WINDOW | DETACHED_PROCESS,
nullptr,
nullptr,
&startup.StartupInfo,
&process);
const DWORD create_error =
created != FALSE ? ERROR_SUCCESS : GetLastError();
DeleteProcThreadAttributeList(attribute_list);
if (created == FALSE) {
CloseHandle(output_read);
CloseHandle(output_write);
CloseHandle(ready_event);
CloseHandle(gen2_ready_event);
std::cerr << "Unable to start the Method 2 worker: "
<< create_error << '\n';
return 1;
}
CloseHandle(output_write);
CloseHandle(process.hThread);
HANDLE waits[] = {ready_event, process.hProcess};
const auto startup_started = GetTickCount64();
DWORD wait = WAIT_TIMEOUT;
while (!pseries::platform::detail::method2_worker_startup_timed_out(
startup_started, GetTickCount64(),
kMethod2WorkerStartupTimeoutMs)) {
wait = WaitForMultipleObjects(
2, waits, FALSE, kMethod2WorkerStartupTimeoutMs);
if (wait != WAIT_TIMEOUT) {
break;
}
}
if (wait == WAIT_OBJECT_0) {
CloseHandle(output_read);
if (verify_gen2) {
HANDLE waits_for_gen2[] = {gen2_ready_event, process.hProcess};
const DWORD gen2_wait = WaitForMultipleObjects(
2, waits_for_gen2, FALSE, kMethod2Gen2VerificationTimeoutMs);
if (gen2_wait == WAIT_OBJECT_0) {
g_method2_gen2_confirmed = true;
g_action_verification_pending = false;
CloseHandle(process.hProcess);
CloseHandle(ready_event);
CloseHandle(gen2_ready_event);
return 0;
}
if (gen2_wait == WAIT_OBJECT_0 + 1) {
DWORD exit_code = 1;
GetExitCodeProcess(process.hProcess, &exit_code);
CloseHandle(process.hProcess);
CloseHandle(ready_event);
CloseHandle(gen2_ready_event);
std::cerr << "Method 2 stopped before Gen2 became stable (exit code "
<< exit_code << ").\n";
return 1;
}
if (gen2_wait == WAIT_FAILED) {
const DWORD error = GetLastError();
CloseHandle(process.hProcess);
CloseHandle(ready_event);
CloseHandle(gen2_ready_event);
std::cerr << "Could not verify Gen2 stability: " << error << '\n';
return 1;
}
g_action_verification_pending = true;
CloseHandle(process.hProcess);
CloseHandle(ready_event);
CloseHandle(gen2_ready_event);
return 0;
}
CloseHandle(process.hProcess);
CloseHandle(ready_event);
CloseHandle(gen2_ready_event);
return 0;
}
if (wait == WAIT_OBJECT_0 + 1) {
DWORD exit_code = 1;
GetExitCodeProcess(process.hProcess, &exit_code);
char error_output[512];
DWORD bytes_read = 0;
while (ReadFile(
output_read, error_output, sizeof(error_output), &bytes_read, nullptr) &&
bytes_read != 0) {
std::cerr.write(error_output, static_cast<std::streamsize>(bytes_read));
}
CloseHandle(output_read);
CloseHandle(process.hProcess);
CloseHandle(ready_event);
CloseHandle(gen2_ready_event);
std::cerr << "The Method 2 worker exited before starting ("
<< exit_code << ").\n";
return 1;
}
CloseHandle(output_read);
HANDLE stop_event = OpenEventW(
EVENT_MODIFY_STATE, FALSE, method2_worker_stop_name);
if (stop_event == nullptr && GetLastError() == ERROR_FILE_NOT_FOUND) {
stop_event = CreateEventW(
nullptr, TRUE, TRUE, method2_worker_stop_name);
}
if (stop_event == nullptr) {
std::cerr << "Unable to open the Method 2 stop event: "
<< GetLastError() << '\n';
} else {
if (!SetEvent(stop_event)) {
std::cerr << "Unable to signal the Method 2 worker to stop: "
<< GetLastError() << '\n';
}
CloseHandle(stop_event);
}
const DWORD stop_wait = WaitForSingleObject(
process.hProcess, kMethod2WorkerStopTimeoutMs);
CloseHandle(process.hProcess);
CloseHandle(ready_event);
CloseHandle(gen2_ready_event);
std::cerr << "Timed out after 120 seconds while waiting for the Method 2 "
"worker to start.\n";
if (stop_wait == WAIT_TIMEOUT) {
std::cerr << "The worker did not stop within 90 seconds and may still be "
"running; it was not force-terminated.\n";
} else if (stop_wait == WAIT_FAILED) {
std::cerr << "Unable to confirm that the Method 2 worker stopped: "
<< GetLastError() << '\n';
}
return 1;
}
int print_method2_runtime_status() {
const auto status = pseries::platform::load_p104_monitor_status();
if (!status.has_value()) {
std::cerr << "Could not read the active Method 2 status: "
<< status.error().message << '\n';
return 1;
}
HANDLE process = pseries::platform::open_method2_worker_process(
status.get().process_id);
if (process == nullptr) {
std::cerr << "The Method 2 status refers to an unavailable process.\n";
return 1;
}
const DWORD process_state = WaitForSingleObject(process, 0);
const DWORD active_process_id = GetProcessId(process);
const std::uint64_t active_process_token =
pseries::platform::p104_process_started_token(process);
CloseHandle(process);
if (process_state != WAIT_TIMEOUT) {
std::cerr << "The Method 2 status process is no longer active.\n";
return 1;
}
if (!pseries::platform::detail::method2_worker_identity_matches(
status.get().process_id,
active_process_id,
status.get().process_started_token,
active_process_token)) {
std::cerr << "The Method 2 status belongs to a different process instance.\n";
return 1;
}
if (!pseries::platform::p104_monitor_status_is_fresh(status.get())) {
std::cerr << "The Method 2 status snapshot is stale.\n";
return 1;
}
if (status.get().method1_passed) {
std::cout << "Method 1: Gen2 applied successfully.\n";
} else {
std::cout << "Method 1: Initial Gen2 probe did not pass.\n";
}
if (status.get().event == "reapplying") {
std::cout << "Method 2: Gen2 downshift confirmed.\n"
<< "Method 2: Reapplying Gen2...\n";
} else if (status.get().event == "awaiting_gen2") {
std::cout << "Method 2: Reapplying Gen2; waiting for stable Gen2.\n";
} else if (status.get().event == "recovery_success") {
std::cout << "Method 2: Recovery successful.\n"
<< "Method 2: Read-only monitoring resumed.\n";
} else if (status.get().event == "recovery_failed") {
std::cout << "Method 2: Protected recovery failed.\n";
} else {
std::cout << "Method 2: Active - read-only monitoring.\n";
}
const auto& sample = status.get().sample;
const bool stable_gen2 = sample.readable &&
sample.gpu_speed == 2 && sample.upstream_speed == 2 &&
sample.gpu_width != 0 &&
sample.gpu_width == sample.upstream_width &&
!sample.gpu_training && !sample.upstream_training;
std::cout << "Status: "
<< (stable_gen2 ? "Gen2 stable." : "Link status is not stable.")
<< '\n';
return 0;
}
int report_gen2_service_summary() {
std::string response;
const auto sent =
pseries::platform::send_service_command("SUMMARY", response);
if (!sent.has_value()) {
std::cerr << "Could not read the completed Gen2 result: "
<< sent.error().message << '\n';
return 1;
}
return report_service_response(response, false);
}
int run_method2() {
g_method2_gen2_confirmed = false;
g_action_verification_pending = false;
g_gen2_method = p2unlock::cli::Gen2Method::unknown;
if (!g_action_progress_shown) {
std::cout << p2unlock::cli::action_progress_message(
p2unlock::cli::ActionKind::gen2) << '\n' << std::flush;
g_action_progress_shown = true;
}
const auto service_active = pseries::platform::p2unlock_service_is_active();
if (!service_active.has_value()) {
std::cerr << "Could not determine whether the P2UNLOCK service is active: "
<< service_active.error().message << '\n';
return 1;
}
if (service_active.get()) {
std::string response;
const auto sent = pseries::platform::send_service_command("GEN 2", response);
if (!sent.has_value()) {
std::cerr << "P2UNLOCK service is active, but the GEN 2 command failed; "
"refusing to start a second local hardware controller: "
<< sent.error().message << '\n';
return 1;
}
const int command_result = report_service_error(response);
if (command_result != 0) {
return command_result;
}
g_gen2_method = p2unlock::cli::Gen2Method::service;
g_action_verification_pending = true;
const int readiness_result = wait_for_gen2_service(true);
if (readiness_result == 0) {
return report_gen2_service_summary();
}
return readiness_result;
}
if (!ensure_method2_service_stopped()) {
return 1;
}
if (method2_worker_running()) {
g_gen2_method = p2unlock::cli::Gen2Method::method2;
const int worker_result = start_method2_worker(true);
if (worker_result == 0) {
return print_method2_runtime_status();
}
return worker_result;
}
bool method1_passed = false;
const auto method1 = pseries::platform::apply_p104_gen2_method1();
if (method1.has_value()) {
pseries::platform::P104HoldRequest probe{};
if (!build_hold_request(probe, 0)) {
return 1;
}
const auto stable =
pseries::platform::p104_gen2_stable(probe, 6000, 500);
if (stable.has_value() && stable.get()) {
g_method2_gen2_confirmed = true;
method1_passed = true;
}
}
g_gen2_method = p2unlock::cli::Gen2Method::method2;
const int worker_result = start_method2_worker(true, method1_passed);
if (worker_result == 0) {
return print_method2_runtime_status();
}
return worker_result;
}
int run_gen(const std::string& value) {
if (value == "2" || value == "gen2" || value == "Gen2") {
return run_method2();
}
std::cerr << "Only Gen2 can be enabled; Gen1 is the stock state.\n";
return 2;
}
#endif
