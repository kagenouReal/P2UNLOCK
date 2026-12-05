int run_bandwidth_worker() {
const auto bandwidth = pseries::platform::measure_cuda_bandwidth();
if (!bandwidth.has_value()) {
std::cerr << "Bandwidth test failed: " << bandwidth.error().message << '\n';
return 1;
}
std::cout << p2unlock::cli::bandwidth_result_message(
bandwidth.get().device_to_host_mib_s,
bandwidth.get().host_to_device_mib_s,
bandwidth.get().device_to_device_mib_s) << '\n';
return 0;
}
int run_bandwidth() {
if (wait_for_gen2_service(false) != 0) {
return 1;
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
std::cerr << "Unable to prepare the CUDA test process: " << error << '\n';
return 1;
}
wchar_t executable[MAX_PATH]{};
const DWORD path_length = GetModuleFileNameW(nullptr, executable, MAX_PATH);
if (path_length == 0 || path_length >= MAX_PATH) {
CloseHandle(output_read);
CloseHandle(output_write);
std::cerr << "Unable to locate the P2UNLOCK executable for the CUDA test.\n";
return 1;
}
std::wstring command = L"\"" +
std::wstring(executable, path_length) + L"\" --bw-worker";
STARTUPINFOW startup{};
startup.cb = sizeof(startup);
startup.dwFlags = STARTF_USESTDHANDLES;
startup.hStdInput = GetStdHandle(STD_INPUT_HANDLE);
startup.hStdOutput = output_write;
startup.hStdError = output_write;
PROCESS_INFORMATION process{};
if (!CreateProcessW(
executable,
command.data(),
nullptr,
nullptr,
TRUE,
CREATE_NO_WINDOW,
nullptr,
nullptr,
&startup,
&process)) {
const DWORD error = GetLastError();
CloseHandle(output_read);
CloseHandle(output_write);
std::cerr << "Unable to start a fresh CUDA test process: "
<< error << '\n';
return 1;
}
CloseHandle(output_write);
CloseHandle(process.hThread);
const DWORD wait = WaitForSingleObject(process.hProcess, 20000);
if (wait != WAIT_OBJECT_0 && wait != WAIT_TIMEOUT) {
const DWORD error = GetLastError();
CloseHandle(output_read);
CloseHandle(process.hProcess);
std::cerr << "Unable to wait for the CUDA test process: "
<< error << '\n';
return 1;
}
if (wait == WAIT_TIMEOUT) {
if (!TerminateProcess(process.hProcess, 1) &&
WaitForSingleObject(process.hProcess, 0) != WAIT_OBJECT_0) {
const DWORD error = GetLastError();
CloseHandle(output_read);
CloseHandle(process.hProcess);
std::cerr << "CUDA test timed out and the worker could not be terminated "
"(Windows error " << error << ").\n";
return 1;
}
const DWORD terminated = WaitForSingleObject(process.hProcess, 5000);
if (terminated != WAIT_OBJECT_0) {
const DWORD error = terminated == WAIT_FAILED ? GetLastError() : ERROR_TIMEOUT;
CloseHandle(output_read);
CloseHandle(process.hProcess);
std::cerr << "Could not confirm CUDA worker termination (Windows error "
<< error << ").\n";
return 1;
}
}
DWORD exit_code = 1;
if (!GetExitCodeProcess(process.hProcess, &exit_code)) {
const DWORD error = GetLastError();
CloseHandle(output_read);
CloseHandle(process.hProcess);
std::cerr << "Could not read CUDA worker exit status: " << error << '\n';
return 1;
}
char output[512];
DWORD bytes_read = 0;
while (ReadFile(
output_read, output, sizeof(output), &bytes_read, nullptr) &&
bytes_read != 0) {
std::cout.write(output, static_cast<std::streamsize>(bytes_read));
}
CloseHandle(output_read);
CloseHandle(process.hProcess);
if (wait == WAIT_TIMEOUT) {
std::cerr << "CUDA test timed out after 20 seconds.\n";
return 1;
}
return static_cast<int>(exit_code);
}
