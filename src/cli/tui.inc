void clear_tui_screen() {
const HANDLE output = GetStdHandle(STD_OUTPUT_HANDLE);
CONSOLE_SCREEN_BUFFER_INFO info{};
if (output == INVALID_HANDLE_VALUE ||
!GetConsoleScreenBufferInfo(output, &info)) {
std::wcout << L"\n";
return;
}
const COORD home{0, 0};
const DWORD cell_count =
static_cast<DWORD>(info.dwSize.X) * static_cast<DWORD>(info.dwSize.Y);
DWORD written = 0;
FillConsoleOutputCharacterW(output, L' ', cell_count, home, &written);
FillConsoleOutputAttribute(output, info.wAttributes, cell_count, home, &written);
SetConsoleCursorPosition(output, home);
}
void set_tui_color(WORD color) {
const HANDLE output = GetStdHandle(STD_OUTPUT_HANDLE);
if (output != INVALID_HANDLE_VALUE) {
SetConsoleTextAttribute(output, color);
}
}
int tui_console_width() {
const HANDLE output = GetStdHandle(STD_OUTPUT_HANDLE);
CONSOLE_SCREEN_BUFFER_INFO info{};
if (output == INVALID_HANDLE_VALUE ||
!GetConsoleScreenBufferInfo(output, &info)) {
return 80;
}
const int width =
static_cast<int>(info.srWindow.Right - info.srWindow.Left + 1);
return std::max(1, width - 1);
}
std::wstring fit_tui_text(std::wstring text, int width) {
if (width <= 0) {
return {};
}
const auto target_width = static_cast<std::size_t>(width);
if (text.size() > target_width) {
text.resize(target_width);
}
text.append(target_width - text.size(), L' ');
return text;
}
void print_tui_rule(int width, WORD color) {
if (width <= 0) {
return;
}
set_tui_color(color);
if (width == 1) {
std::wcout << L"+\n";
return;
}
std::wcout << L"+" << std::wstring(static_cast<std::size_t>(width - 2), L'-')
<< L"+\n";
}
void print_tui_panel_row(
const std::wstring& left,
const std::wstring& right,
int width,
bool selected,
WORD accent,
WORD muted) {
if (width <= 0) {
return;
}
const std::wstring button = L"[ " + left + L" ]";
const int content_width = std::max(0, width - 4);
if (width < 4) {
set_tui_color(selected ? accent | FOREGROUND_INTENSITY : accent);
std::wcout << fit_tui_text(button, width) << L'\n';
set_tui_color(muted);
return;
}
std::wcout << L"| ";
if (content_width < static_cast<int>(button.size()) + 5) {
set_tui_color(selected ? accent | FOREGROUND_INTENSITY : accent);
std::wcout << fit_tui_text(button, content_width);
set_tui_color(muted);
std::wcout << L" |\n";
return;
}
constexpr int separator_width = 3;
const int columns_width = content_width - separator_width;
const int left_width = std::min(
static_cast<int>(button.size()), (columns_width * 5) / 9);
const int right_width = columns_width - left_width;
if (selected) {
const WORD button_color =
BACKGROUND_RED | BACKGROUND_GREEN | BACKGROUND_BLUE |
BACKGROUND_INTENSITY;
set_tui_color(button_color);
std::wcout << fit_tui_text(button, left_width);
} else {
set_tui_color(accent);
std::wcout << fit_tui_text(button, left_width);
}
set_tui_color(muted);
std::wcout << L" | " << fit_tui_text(right, right_width) << L" |\n";
}
void draw_tui_dashboard(std::size_t selected_action, int width) {
const WORD normal = FOREGROUND_RED | FOREGROUND_GREEN | FOREGROUND_BLUE;
const WORD accent = normal | FOREGROUND_INTENSITY;
const WORD highlight =
FOREGROUND_RED | FOREGROUND_GREEN | FOREGROUND_BLUE | FOREGROUND_INTENSITY;
const WORD muted = FOREGROUND_RED | FOREGROUND_GREEN | FOREGROUND_BLUE;
const WORD header = highlight;
const auto header_lines = p2unlock::cli::dashboard_header_lines();
set_tui_color(header);
std::wcout << fit_tui_text(L"  " + std::wstring(header_lines[0]), width)
<< L"\n";
set_tui_color(normal);
std::wcout << fit_tui_text(L"  " + std::wstring(header_lines[1]), width)
<< L"\n";
print_tui_rule(width, accent);
set_tui_color(highlight);
std::wcout << fit_tui_text(L"  " + std::wstring(header_lines[2]), width)
<< L"\n";
print_tui_rule(width, accent);
set_tui_color(highlight);
std::wcout << fit_tui_text(L"  " + std::wstring(header_lines[3]), width)
<< L"\n";
set_tui_color(normal);
std::wcout << fit_tui_text(L"  " + std::wstring(header_lines[4]), width)
<< L"\n";
set_tui_color(muted);
std::wcout << L"\n"
<< L"\n";
print_tui_rule(width, accent);
set_tui_color(highlight);
std::wcout << fit_tui_text(L"| CONTROL ACTIONS |", width) << L"\n";
print_tui_panel_row(
L"Status",
L"Inspect current PCIe links.",
width,
selected_action == 0,
accent,
muted);
print_tui_panel_row(
L"Enable Gen2",
L"Method 1 first; Method 2 fallback if needed.",
width,
selected_action == 1,
accent,
muted);
print_tui_panel_row(
L"Set width x8",
L"Request x8; report the negotiated link width.",
width,
selected_action == 2,
accent,
muted);
print_tui_panel_row(
L"Set width x16",
L"Request x16; report the negotiated link width.",
width,
selected_action == 3,
accent,
muted);
print_tui_panel_row(
L"Bandwidth test",
L"Run the CUDA bandwidth test.",
width,
selected_action == 4,
accent,
muted);
print_tui_panel_row(
L"Install",
L"Install the startup service.",
width,
selected_action == 5,
accent,
muted);
print_tui_panel_row(
L"Uninstall",
L"Remove service/profile.",
width,
selected_action == 6,
accent,
muted);
print_tui_rule(width, accent);
set_tui_color(muted);
std::wcout << fit_tui_text(L"  Administrator required for hardware actions", width)
<< L"\n"
<< L"\n";
set_tui_color(normal);
}
void draw_tui_prompt_bar(int width) {
set_tui_color(FOREGROUND_RED | FOREGROUND_GREEN | FOREGROUND_BLUE);
std::wcout << fit_tui_text(
width >= 40 ? L"  UP/DOWN MOVE  |  ENTER OPEN  |  Q QUIT"
: L"UP/DOWN  ENTER  Q QUIT",
width) << L"\n\n" << std::flush;
}
std::wstring widen_result_text(const std::string& text) {
if (text.empty()) {
return {};
}
const int required = MultiByteToWideChar(
CP_UTF8, MB_ERR_INVALID_CHARS, text.data(),
static_cast<int>(text.size()), nullptr, 0);
if (required <= 0) {
const int legacy_required = MultiByteToWideChar(
CP_ACP, 0, text.data(), static_cast<int>(text.size()), nullptr, 0);
if (legacy_required <= 0) {
return std::wstring(text.begin(), text.end());
}
std::wstring legacy(static_cast<std::size_t>(legacy_required), L'\0');
const int legacy_written = MultiByteToWideChar(
CP_ACP, 0, text.data(), static_cast<int>(text.size()),
legacy.data(), legacy_required);
if (legacy_written != legacy_required) {
return std::wstring(text.begin(), text.end());
}
return legacy;
}
std::wstring result(static_cast<std::size_t>(required), L'\0');
const int written = MultiByteToWideChar(
CP_UTF8, MB_ERR_INVALID_CHARS, text.data(),
static_cast<int>(text.size()), result.data(), required);
if (written != required) {
return {};
}
return result;
}
std::wstring tui_field_label(std::wstring key) {
if (key == L"service") {
return L"P2UNLOCK service";
}
if (key == L"method2") {
return L"Method 2 worker";
}
if (key == L"declared") {
return L"Declared width";
}
if (key == L"negotiated") {
return L"Negotiated width";
}
if (key == L"requested_width") {
return L"Requested width";
}
if (key == L"device_to_host_mib_s") {
return L"Device to host bandwidth (MiB/s)";
}
if (key == L"host_to_device_mib_s") {
return L"Host to device bandwidth (MiB/s)";
}
if (key == L"device_to_device_mib_s") {
return L"Device to device bandwidth (MiB/s)";
}
if (key == L"gpu_bdf") {
return L"GPU location";
}
if (key == L"gpu_id") {
return L"GPU ID";
}
if (key == L"gpu_generation") {
return L"Active link generation";
}
if (key == L"gpu_width") {
return L"Active link width";
}
if (key == L"gpu_max_generation") {
return L"GPU maximum generation";
}
if (key == L"gpu_max_width") {
return L"GPU maximum width";
}
if (key == L"gpu_training") {
return L"GPU link training";
}
if (key == L"upstream_bdf") {
return L"Upstream bridge location";
}
if (key == L"upstream_id") {
return L"Upstream bridge ID";
}
if (key == L"upstream_generation" || key == L"bridge_generation") {
return L"Upstream current generation";
}
if (key == L"upstream_width" || key == L"bridge_width") {
return L"Upstream negotiated width";
}
if (key == L"upstream_max_generation") {
return L"Upstream maximum generation";
}
if (key == L"upstream_max_width") {
return L"Upstream maximum width";
}
if (key == L"upstream_training") {
return L"Upstream link training";
}
std::replace(key.begin(), key.end(), L'_', L' ');
bool capitalize = true;
for (auto& character : key) {
if (capitalize && character >= L'a' && character <= L'z') {
character = static_cast<wchar_t>(character - L'a' + L'A');
}
capitalize = character == L' ';
}
return key;
}
void print_tui_wrapped(const std::wstring& text, int width) {
if (width <= 0) {
return;
}
const int indent = width >= 3 ? 2 : 0;
const int content_width = width - indent;
std::wistringstream words(text);
std::wstring word;
std::wstring line;
const auto emit_line = [&]() {
if (!line.empty()) {
std::wcout << std::wstring(static_cast<std::size_t>(indent), L' ')
<< fit_tui_text(line, content_width) << L"\n";
line.clear();
}
};
while (words >> word) {
if (word.size() > static_cast<std::size_t>(content_width)) {
emit_line();
for (std::size_t offset = 0; offset < word.size();) {
const auto count = std::min<std::size_t>(
static_cast<std::size_t>(content_width), word.size() - offset);
line.assign(word, offset, count);
offset += count;
if (offset < word.size()) {
emit_line();
}
}
continue;
}
if (!line.empty() &&
line.size() + 1 + word.size() >
static_cast<std::size_t>(content_width)) {
emit_line();
}
if (!line.empty()) {
line += L' ';
}
line += word;
}
emit_line();
}
void render_tui_output(const std::wstring& text, int width, bool is_error) {
std::wistringstream lines(text);
std::wstring line;
bool printed_section = false;
while (std::getline(lines, line)) {
const auto first = line.find_first_not_of(L" \t\r");
if (first == std::wstring::npos) {
continue;
}
line.erase(0, first);
if (!printed_section) {
set_tui_color(FOREGROUND_RED | FOREGROUND_GREEN | FOREGROUND_BLUE |
FOREGROUND_INTENSITY);
std::wcout << fit_tui_text(
is_error ? L"ISSUES" : L"DETAILS", width) << L"\n";
set_tui_color(FOREGROUND_RED | FOREGROUND_GREEN | FOREGROUND_BLUE);
printed_section = true;
}
if (line.rfind(L"OK ", 0) == 0) {
const bool has_detailed_links =
line.find(L"gpu_") != std::wstring::npos;
std::wistringstream fields(line.substr(3));
std::wstring field;
bool first_field = true;
while (fields >> field) {
const auto separator = field.find(L'=');
if (separator == std::wstring::npos) {
if (first_field) {
print_tui_wrapped(L"Result: " + field, width);
}
first_field = false;
continue;
}
const std::wstring key = field.substr(0, separator);
std::wstring value = field.substr(separator + 1);
if (key == L"gpu_generation" || key == L"upstream_generation" ||
key == L"bridge_generation" || key == L"gpu_max_generation" ||
key == L"upstream_max_generation") {
if (value == L"1") value = L"Gen1";
else if (value == L"2") value = L"Gen2";
else if (value == L"3") value = L"Gen3";
else if (value == L"4") value = L"Gen4";
else if (value == L"5") value = L"Gen5";
else if (value == L"0") value = L"Unknown";
}
if (has_detailed_links &&
(key == L"declared" || key == L"negotiated")) {
first_field = false;
continue;
}
if ((key == L"declared" || key == L"negotiated" ||
key == L"requested_width" || key == L"gpu_width" ||
key == L"gpu_max_width" || key == L"upstream_width" ||
key == L"upstream_max_width") &&
!value.empty() && value != L"unknown") {
value = L"x" + value;
}
print_tui_wrapped(tui_field_label(key) + L": " + value, width);
first_field = false;
}
continue;
}
print_tui_wrapped(line, width);
}
}
int run_tui() {
const HANDLE input = GetStdHandle(STD_INPUT_HANDLE);
const HANDLE output = GetStdHandle(STD_OUTPUT_HANDLE);
DWORD input_mode = 0;
DWORD output_mode = 0;
if (input == INVALID_HANDLE_VALUE || output == INVALID_HANDLE_VALUE ||
!GetConsoleMode(input, &input_mode) ||
!GetConsoleMode(output, &output_mode)) {
std::wcerr << L"The TUI requires interactive console input and output.\n";
return 2;
}
int width = tui_console_width();
std::size_t selected_action = 0;
for (;;) {
width = tui_console_width();
clear_tui_screen();
draw_tui_dashboard(selected_action, width);
draw_tui_prompt_bar(width);
bool confirmed = false;
while (!confirmed) {
const int key = _getwch();
if (key == 0 || key == 0xE0) {
const int arrow = _getwch();
if (arrow == 72) {
selected_action = selected_action == 0 ? 6 : selected_action - 1;
break;
}
if (arrow == 80) {
selected_action = (selected_action + 1) % 7;
break;
}
continue;
}
if (key == L'q' || key == L'Q') {
return 0;
}
if (key == L'\r' || key == L'\n') {
confirmed = true;
}
}
if (!confirmed) {
continue;
}
clear_tui_screen();
const WORD normal =
FOREGROUND_RED | FOREGROUND_GREEN | FOREGROUND_BLUE;
const WORD highlight = normal | FOREGROUND_INTENSITY;
set_tui_color(highlight);
std::wcout << fit_tui_text(L"P2UNLOCK  /  ACTION RESULT", width)
<< L"\n";
set_tui_color(normal);
print_tui_rule(width, normal);
const wchar_t* const action_names[] = {
L"Status",
L"Enable Gen2",
L"Set width x8",
L"Set width x16",
L"Bandwidth test",
L"Install",
L"Uninstall"};
print_tui_wrapped(
L"Action: " + std::wstring(action_names[selected_action]), width);
if (selected_action == 0) {
print_tui_wrapped(
L"Checking service or local PCIe status...", width);
std::wcout.flush();
} else if (selected_action == 1 || selected_action == 5) {
const auto kind = selected_action == 1
? p2unlock::cli::ActionKind::gen2
: p2unlock::cli::ActionKind::install;
print_tui_wrapped(
widen_result_text(std::string(
p2unlock::cli::action_progress_message(kind))),
width);
std::wcout.flush();
}
std::wcout << L"\n";
g_action_progress_shown = selected_action == 1 || selected_action == 5;
g_action_verification_pending = false;
g_method2_gen2_confirmed = false;
std::ostringstream captured_output;
std::ostringstream captured_error;
std::wostringstream captured_wide_output;
std::wostringstream captured_wide_error;
std::cout.flush();
std::cerr.flush();
std::wcout.flush();
std::wcerr.flush();
auto* const old_stdout = std::cout.rdbuf(captured_output.rdbuf());
auto* const old_stderr = std::cerr.rdbuf(captured_error.rdbuf());
auto* const old_wstdout = std::wcout.rdbuf(captured_wide_output.rdbuf());
auto* const old_wstderr = std::wcerr.rdbuf(captured_wide_error.rdbuf());
int result = 0;
if (selected_action == 0) {
result = run_status();
} else if (selected_action == 1) {
result = run_gen("2");
} else if (selected_action == 2) {
result = run_width("8");
} else if (selected_action == 3) {
result = run_width("16");
} else if (selected_action == 4) {
result = run_bandwidth();
} else if (selected_action == 5) {
result = run_install();
} else if (selected_action == 6) {
result = run_uninstall();
} else {
captured_wide_error << L"Invalid action selection.\n";
result = 2;
}
std::cout.flush();
std::cerr.flush();
std::wcout.flush();
std::wcerr.flush();
std::cout.rdbuf(old_stdout);
std::cerr.rdbuf(old_stderr);
std::wcout.rdbuf(old_wstdout);
std::wcerr.rdbuf(old_wstderr);
g_action_progress_shown = false;
print_tui_rule(width, normal);
set_tui_color(highlight);
std::wostringstream result_heading;
const auto disposition = p2unlock::cli::action_disposition(
result, g_action_verification_pending);
const wchar_t* const result_label =
disposition == p2unlock::cli::ActionDisposition::completed
? L"COMPLETED"
: (disposition ==
p2unlock::cli::ActionDisposition::running_unverified
? L"IN PROGRESS - GEN2 NOT VERIFIED"
: L"FAILED");
result_heading << result_label
<< L"  (exit code " << result << L")";
std::wcout << fit_tui_text(result_heading.str(), width) << L"\n\n";
set_tui_color(normal);
std::wstring output_text = widen_result_text(captured_output.str());
output_text += captured_wide_output.str();
std::wstring error_text = widen_result_text(captured_error.str());
error_text += captured_wide_error.str();
render_tui_output(output_text, width, false);
render_tui_output(error_text, width, true);
std::wcout << L"\n";
print_tui_rule(width, normal);
std::wcout << fit_tui_text(L"Press any key to return to the menu.", width)
<< std::flush;
_getwch();
}
}
bool process_is_elevated(DWORD& error) {
HANDLE token = nullptr;
if (!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &token)) {
error = GetLastError();
return false;
}
TOKEN_ELEVATION elevation{};
DWORD returned = 0;
const BOOL queried = GetTokenInformation(
token, TokenElevation, &elevation, sizeof(elevation), &returned);
error = queried ? ERROR_SUCCESS : GetLastError();
CloseHandle(token);
return queried && elevation.TokenIsElevated != 0;
}
int warn_if_not_elevated() {
DWORD error = ERROR_SUCCESS;
if (process_is_elevated(error)) {
return 0;
}
std::wcerr << L"WARNING: P2UNLOCK must be run as Administrator.\n"
<< L"Right-click the EXE and choose 'Run as administrator'.\n";
if (error != ERROR_SUCCESS) {
std::wcerr << L"Could not verify elevation (Windows error "
<< error << L").\n";
}
HANDLE input = GetStdHandle(STD_INPUT_HANDLE);
DWORD mode = 0;
if (input != INVALID_HANDLE_VALUE && GetConsoleMode(input, &mode)) {
std::wcerr << L"Press any key to close." << std::flush;
_getwch();
} else {
std::wcerr << L"\n";
}
return 1;
}
