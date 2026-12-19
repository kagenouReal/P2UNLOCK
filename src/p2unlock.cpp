#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <exception>
#include <filesystem>
#include <functional>
#include <iomanip>
#include <iostream>
#include <limits>
#include <memory>
#include <mutex>
#include <new>
#include <optional>
#include <span>
#include <sstream>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <variant>
#include <vector>
#define P2UNLOCK_GEN2_CORE_DECLARATIONS
#include "cli/gen2.inc"
#undef P2UNLOCK_GEN2_CORE_DECLARATIONS
#include "service_creation.hpp"
namespace pseries {
struct PciBdf {
std::uint16_t domain{};
std::uint8_t bus{};
std::uint8_t device{};
std::uint8_t function{};
[[nodiscard]] bool is_valid() const noexcept;
};
struct PciBusAddress {
std::uint8_t bus{};
std::uint8_t device{};
std::uint8_t function{};
};
struct HardwareIdentity {
std::uint16_t vendor_id{};
std::uint16_t device_id{};
std::optional<std::uint16_t> subsystem_vendor_id;
std::optional<std::uint16_t> subsystem_device_id;
std::optional<PciBdf> bdf;
};
enum class LinkGeneration : std::uint8_t {
unknown,
gen1,
gen2,
gen3,
gen4,
gen5,
};
enum class LinkTrainingState : std::uint8_t {
unknown,
training,
stable,
};
struct LinkWidth {
std::uint8_t lanes{};
};
struct PcieLinkInformation {
LinkGeneration current_generation{LinkGeneration::unknown};
LinkWidth negotiated_width{};
std::optional<LinkGeneration> maximum_generation;
std::optional<LinkWidth> maximum_width;
LinkTrainingState training_state{LinkTrainingState::unknown};
std::uint16_t capability_offset{};
std::uint16_t link_control_offset{};
std::uint16_t link_control_2_offset{};
};
enum class ErrorCode {
none,
invalid_argument,
invalid_configuration,
invalid_recovery_state,
unsupported,
not_implemented,
hardware_not_found,
service_error,
};
struct Error {
ErrorCode code{ErrorCode::none};
std::string message;
};
template<typename T>
struct Result {
std::variant<T, Error> value;
[[nodiscard]] bool has_value() const noexcept {
return std::holds_alternative<T>(value);
}
[[nodiscard]] const T& get() const {
return std::get<T>(value);
}
[[nodiscard]] T& get() {
return std::get<T>(value);
}
[[nodiscard]] const Error& error() const {
return std::get<Error>(value);
}
};
template<>
struct Result<void> {
std::optional<Error> error_value;
[[nodiscard]] bool has_value() const noexcept {
return !error_value.has_value();
}
[[nodiscard]] const Error& error() const {
return *error_value;
}
};
}
namespace pseries {
[[nodiscard]] Result<HardwareIdentity> parse_pci_hardware_id(std::string_view text);
[[nodiscard]] Result<PciBusAddress> parse_windows_pci_address(
std::uint32_t bus_number,
std::uint32_t address);
using PciConfigDwordReader = std::function<Result<std::uint32_t>(std::uint16_t)>;
[[nodiscard]] Result<PcieLinkInformation> decode_pcie_link_registers(
std::uint32_t link_capability,
std::uint32_t link_status);
[[nodiscard]] bool is_stable_gen2_link_sample(
std::uint16_t gpu_status,
std::uint16_t upstream_status) noexcept;
[[nodiscard]] Result<PcieLinkInformation> read_pcie_link_information(
const PciConfigDwordReader& read_config_dword);
struct McfgAllocation {
std::uint64_t base_address{};
std::uint16_t segment{};
std::uint8_t start_bus{};
std::uint8_t end_bus{};
};
[[nodiscard]] Result<std::vector<McfgAllocation>> parse_mcfg_table(
std::span<const std::uint8_t> table);
[[nodiscard]] Result<PciBdf> resolve_mcfg_bdf(
std::span<const McfgAllocation> allocations,
const PciBusAddress& bus_address);
[[nodiscard]] Result<std::uint64_t> pci_ecam_address(
std::span<const McfgAllocation> allocations,
const PciBdf& bdf,
std::uint16_t register_offset,
std::uint8_t access_width);
}
namespace pseries {
enum class P104Profile : std::uint8_t {
gen1_4x,
gen1_8x,
gen1_16x,
gen2_4x,
gen2_8x,
gen2_16x,
};
struct P104ServiceProfile {
std::uint32_t schema_version{2};
P104Profile profile{P104Profile::gen2_8x};
bool decorative_x16{true};
std::string driver_path;
};
[[nodiscard]] const char* p104_profile_name(P104Profile profile) noexcept;
[[nodiscard]] Result<P104Profile> parse_p104_profile(std::string_view name) noexcept;
[[nodiscard]] Result<std::uint8_t> p104_profile_lanes(P104Profile profile) noexcept;
[[nodiscard]] Result<LinkGeneration> p104_profile_generation(
P104Profile profile) noexcept;
[[nodiscard]] Result<P104Profile> make_p104_profile(
LinkGeneration generation,
std::uint8_t lanes) noexcept;
[[nodiscard]] Result<P104ServiceProfile> parse_p104_service_profile(
std::string_view text) noexcept;
[[nodiscard]] Result<std::string> serialize_p104_service_profile(
const P104ServiceProfile& profile);
constexpr std::uint16_t nvidia_vendor_id{0x10DE};
constexpr std::uint16_t p104_100_device_id{0x1B87};
constexpr std::uint16_t p104_101_device_id{0x1BC7};
[[nodiscard]] bool is_supported_unlock_gpu(
std::uint16_t vendor_id,
std::uint16_t device_id) noexcept;
[[nodiscard]] bool is_known_p_series_gpu(const HardwareIdentity& identity) noexcept;
}
namespace pseries {
enum class RecoveryStateStatus : std::uint8_t {
none,
pending,
recovering,
recovered,
blocked,
};
struct RecoveryRecordHeader {
std::uint32_t magic{};
std::uint32_t version{};
std::uint32_t payload_size{};
};
enum class JournalRegisterKind : std::uint8_t {
gpu_config = 1,
upstream_config = 2,
gpu_bar0 = 3,
};
enum class JournalWriteState : std::uint8_t {
planned = 1,
pending,
applied,
restored,
};
struct JournalRegisterSnapshot {
JournalRegisterKind kind{JournalRegisterKind::gpu_config};
std::uint32_t offset{};
std::uint8_t width{};
JournalWriteState state{JournalWriteState::planned};
std::uint32_t before{};
std::uint32_t intended{};
};
enum class P104TransactionPhase : std::uint8_t {
prepared = 1,
gpu_disabled,
temporary_access,
width_configured,
link_retrained,
gpu_enabled,
speed_configured,
verified,
committed,
recovery_required,
recovering,
recovered,
blocked,
policy_armed,
};
struct P104TransactionJournal {
std::uint64_t transaction_id{};
PciBdf gpu_bdf{0, 1, 0, 0};
PciBdf upstream_bdf{0, 0, 1, 0};
std::uint16_t gpu_vendor_id{nvidia_vendor_id};
std::uint16_t gpu_device_id{p104_100_device_id};
std::uint16_t upstream_vendor_id{0x8086};
std::uint16_t upstream_device_id{0x0151};
LinkGeneration initial_generation{LinkGeneration::gen1};
LinkWidth initial_width{4};
LinkGeneration target_generation{LinkGeneration::gen2};
LinkWidth accepted_width_ceiling{8};
P104TransactionPhase phase{P104TransactionPhase::prepared};
std::vector<JournalRegisterSnapshot> snapshots;
};
using PersistP104TransactionJournal =
std::function<Result<void>(const P104TransactionJournal&)>;
using ReadJournaledRegister =
std::function<Result<std::uint32_t>(const JournalRegisterSnapshot&)>;
using ApplyAndVerifyJournaledWrite =
std::function<Result<void>(const JournalRegisterSnapshot&)>;
[[nodiscard]] Result<void> validate_transaction_journal(
const P104TransactionJournal& journal) noexcept;
[[nodiscard]] bool p104_journal_allows_safe_gen1_recovery(
const P104TransactionJournal& journal,
const PcieLinkInformation& gpu_link,
const PcieLinkInformation& upstream_link,
bool gen2_reapply_requested) noexcept;
[[nodiscard]] bool p104_journal_allows_safe_gen2_width_rebase(
const P104TransactionJournal& journal,
const PcieLinkInformation& gpu_link,
const PcieLinkInformation& upstream_link,
std::uint8_t target_lanes,
bool explicit_width_request) noexcept;
[[nodiscard]] bool p104_journal_allows_safe_gen2_width_completion(
const P104TransactionJournal& journal,
const PcieLinkInformation& gpu_link,
const PcieLinkInformation& upstream_link,
std::uint8_t target_lanes,
bool explicit_width_request) noexcept;
[[nodiscard]] bool p104_journal_allows_safe_gen2_speed_completion(
const P104TransactionJournal& journal,
const PcieLinkInformation& gpu_link,
const PcieLinkInformation& upstream_link) noexcept;
[[nodiscard]] bool p104_journal_allows_safe_gen1_width_completion(
const P104TransactionJournal& journal,
const PcieLinkInformation& gpu_link,
const PcieLinkInformation& upstream_link,
std::uint8_t target_lanes,
bool explicit_width_request) noexcept;
[[nodiscard]] bool p104_journal_allows_safe_gen1_width_restart(
const P104TransactionJournal& journal,
const PcieLinkInformation& gpu_link,
const PcieLinkInformation& upstream_link,
std::uint8_t target_lanes,
bool explicit_saved_target) noexcept;
[[nodiscard]] bool p104_journal_allows_safe_gen1_speed_reapply(
const P104TransactionJournal& journal,
const PcieLinkInformation& gpu_link,
const PcieLinkInformation& upstream_link,
std::uint8_t target_lanes) noexcept;
[[nodiscard]] bool p104_journal_register_matches_restored_baseline(
const JournalRegisterSnapshot& snapshot,
std::uint32_t observed_value) noexcept;
[[nodiscard]] bool p104_journal_register_matches_transaction_mask(
const JournalRegisterSnapshot& snapshot,
std::uint32_t observed_value,
std::uint32_t expected_value) noexcept;
[[nodiscard]] std::uint32_t p104_journal_restore_transaction_mask(
const JournalRegisterSnapshot& snapshot,
std::uint32_t current_value) noexcept;
[[nodiscard]] Result<std::vector<std::uint8_t>> serialize_transaction_journal(
const P104TransactionJournal& journal);
[[nodiscard]] Result<P104TransactionJournal> parse_transaction_journal(
std::span<const std::uint8_t> bytes);
[[nodiscard]] Result<P104TransactionPhase> advance_transaction_phase(
P104TransactionPhase current,
P104TransactionPhase next) noexcept;
[[nodiscard]] Result<JournalWriteState> advance_journal_write_state(
JournalWriteState current,
JournalWriteState next) noexcept;
[[nodiscard]] Result<void> apply_journaled_write(
P104TransactionJournal& journal,
std::size_t snapshot_index,
const PersistP104TransactionJournal& persist,
const ReadJournaledRegister& read_current,
const ApplyAndVerifyJournaledWrite& apply_and_verify);
Result<RecoveryStateStatus> parse_recovery_state(
std::span<const std::uint8_t> bytes) noexcept;
struct P104InitialRegisters {
std::uint32_t upstream_3e{};
std::uint32_t upstream_link_control{};
std::uint32_t upstream_link_control_2{};
std::uint16_t upstream_link_control_offset{};
std::uint16_t upstream_link_control_2_offset{};
std::uint32_t gpu_04{};
std::uint32_t gpu_10{};
std::uint32_t gpu_a8{};
std::uint32_t bar0_88610{};
std::uint32_t bar0_8841c{};
std::uint32_t bar0_8872c{};
std::uint32_t bar0_8c040{};
};
struct P104SpeedRegisters {
std::uint32_t upstream_link_control_2{};
std::uint16_t upstream_link_control_2_offset{};
std::uint16_t gpu_link_control_2_offset{};
std::uint8_t gpu_link_control_2_width{2};
std::uint32_t gpu_link_control_2{};
std::uint32_t bar0_88610{};
std::uint32_t bar0_8841c{};
std::uint32_t bar0_8872c{};
std::uint32_t bar0_8c040{};
};
struct P104TargetProfile {
std::uint8_t lanes{};
std::uint32_t policy_clear_mask{};
std::uint32_t policy_high_value{};
std::uint32_t policy_aux_or{};
std::uint32_t width_value{};
std::uint32_t width_finish_value{};
bool has_width_phase{false};
bool has_width_finish{false};
std::uint32_t speed_pre_commit{};
std::uint32_t speed_commit{};
};
struct P104TargetSelection {
P104TargetProfile request;
std::uint8_t accepted_lanes{};
};
enum class P104PlanAction : std::uint8_t {
apply_transaction,
already_satisfied,
requested_target_unavailable,
};
[[nodiscard]] P104PlanAction p104_plan_action(
bool already_target,
bool target_reached) noexcept;
[[nodiscard]] bool p104_width_target_supported(
const PcieLinkInformation& upstream_link,
std::uint8_t target_lanes) noexcept;
[[nodiscard]] Result<LinkGeneration> p104_width_only_target_generation(
LinkGeneration current_generation) noexcept;
[[nodiscard]] Result<LinkGeneration> p104_width_change_transaction_generation(
LinkGeneration current_generation,
std::uint8_t current_lanes,
std::uint8_t target_lanes) noexcept;
[[nodiscard]] Result<LinkGeneration> p104_width_profile_generation(
LinkGeneration current_generation,
LinkGeneration saved_target_generation) noexcept;
[[nodiscard]] Result<P104TargetSelection> resolve_p104_target_selection(
std::uint8_t requested_lanes,
std::uint8_t gpu_maximum_lanes,
std::uint8_t upstream_maximum_lanes);
[[nodiscard]] Result<std::vector<JournalRegisterSnapshot>> build_p104_policy_and_width_plan(
const P104InitialRegisters& registers,
std::uint8_t target_lanes,
LinkGeneration target_generation = LinkGeneration::gen2,
bool include_width_phase = true);
[[nodiscard]] Result<std::vector<JournalRegisterSnapshot>> build_p104_speed_plan(
const P104SpeedRegisters& registers,
std::uint8_t target_lanes,
LinkGeneration target_generation = LinkGeneration::gen2);
[[nodiscard]] Result<std::uint32_t> build_p104_gen1_policy_value(
std::uint8_t lanes);
constexpr std::uint32_t kP104LinkConfig0Offset = 0x8C040u;
constexpr std::uint32_t kP104LinkConfigWidthMask = 0xF8000000u;
constexpr std::uint32_t kP104DecorativeX16Value = 0x80000000u;
constexpr std::uint32_t kP104LinkConfigWidthBits = 0xE0000000u;
constexpr std::uint32_t kP104LinkConfigBit29 = 0x20000000u;
constexpr std::uint32_t kP104LinkConfigBit30 = 0x40000000u;
[[nodiscard]] bool is_p104_link_config_value_legal(std::uint32_t value) noexcept;
[[nodiscard]] Result<std::uint32_t> build_p104_declaration_value(
std::uint32_t current,
std::uint8_t lanes);
[[nodiscard]] Result<std::uint32_t> build_p104_decorative_x16_value(
std::uint32_t current);
}
namespace pseries {
bool PciBdf::is_valid() const noexcept {
return device <= 0x1fu && function <= 0x07u;
}
}
namespace pseries {
namespace {
char ascii_upper(char value) noexcept {
if (value >= 'a' && value <= 'z') {
return static_cast<char>(value - ('a' - 'A'));
}
return value;
}
bool starts_with_ascii_case_insensitive(std::string_view text, std::string_view prefix) noexcept {
if (text.size() < prefix.size()) {
return false;
}
for (std::size_t index = 0; index < prefix.size(); ++index) {
if (ascii_upper(text[index]) != ascii_upper(prefix[index])) {
return false;
}
}
return true;
}
std::optional<std::size_t> find_ascii_case_insensitive(
std::string_view text,
std::string_view token) noexcept {
if (token.size() > text.size()) {
return std::nullopt;
}
for (std::size_t start = 0; start <= text.size() - token.size(); ++start) {
if (starts_with_ascii_case_insensitive(text.substr(start), token)) {
return start;
}
}
return std::nullopt;
}
int hex_value(char value) noexcept {
if (value >= '0' && value <= '9') {
return value - '0';
}
value = ascii_upper(value);
if (value >= 'A' && value <= 'F') {
return value - 'A' + 10;
}
return -1;
}
bool is_field_delimiter(std::string_view text, std::size_t position) noexcept {
return position == text.size() || text[position] == '&' || text[position] == '\\';
}
std::optional<std::uint16_t> parse_hex_at(
std::string_view text,
std::size_t first_digit,
bool& malformed) noexcept {
if (first_digit > text.size() || text.size() - first_digit < 4) {
malformed = true;
return std::nullopt;
}
std::uint16_t value = 0;
for (std::size_t index = first_digit; index < first_digit + 4; ++index) {
const auto digit = hex_value(text[index]);
if (digit < 0) {
malformed = true;
return std::nullopt;
}
value = static_cast<std::uint16_t>((value << 4) | static_cast<std::uint16_t>(digit));
}
return value;
}
std::optional<std::uint16_t> parse_hex_field(
std::string_view text,
std::string_view marker,
bool& malformed) noexcept {
const auto position = find_ascii_case_insensitive(text, marker);
if (!position) {
return std::nullopt;
}
if (*position == 0 || (text[*position - 1] != '\\' && text[*position - 1] != '&')) {
malformed = true;
return std::nullopt;
}
const auto first_digit = *position + marker.size();
const auto value = parse_hex_at(text, first_digit, malformed);
if (value && !is_field_delimiter(text, first_digit + 4)) {
malformed = true;
return std::nullopt;
}
return value;
}
}
bool is_stable_gen2_link_sample(
std::uint16_t gpu_status,
std::uint16_t upstream_status) noexcept {
constexpr std::uint16_t speed_mask = 0x000Fu;
constexpr std::uint16_t width_mask = 0x03F0u;
constexpr std::uint16_t training_mask = 0x0800u;
const auto gpu_width = static_cast<std::uint16_t>(
(gpu_status & width_mask) >> 4);
const auto upstream_width = static_cast<std::uint16_t>(
(upstream_status & width_mask) >> 4);
return (gpu_status & speed_mask) == 2u &&
(upstream_status & speed_mask) == 2u &&
(gpu_status & training_mask) == 0 &&
(upstream_status & training_mask) == 0 &&
gpu_width != 0 && gpu_width == upstream_width;
}
Result<HardwareIdentity> parse_pci_hardware_id(std::string_view text) {
if (!starts_with_ascii_case_insensitive(text, "PCI\\")) {
return Result<HardwareIdentity>{{Error{
ErrorCode::invalid_argument,
"Hardware ID must use the PCI enumerator"}}};
}
bool malformed = false;
const auto vendor_id = parse_hex_field(text, "VEN_", malformed);
const auto device_id = parse_hex_field(text, "DEV_", malformed);
if (malformed || !vendor_id || !device_id) {
return Result<HardwareIdentity>{{Error{
ErrorCode::invalid_argument,
"PCI hardware ID has a missing or malformed vendor/device field"}}};
}
HardwareIdentity identity{};
identity.vendor_id = *vendor_id;
identity.device_id = *device_id;
if (const auto subsystem = find_ascii_case_insensitive(text, "SUBSYS_")) {
const auto first_digit = *subsystem + std::string_view("SUBSYS_").size();
if (*subsystem == 0 ||
(text[*subsystem - 1] != '\\' && text[*subsystem - 1] != '&') ||
first_digit > text.size() ||
text.size() - first_digit < 8 ||
!is_field_delimiter(text, first_digit + 8)) {
return Result<HardwareIdentity>{{Error{
ErrorCode::invalid_argument,
"PCI hardware ID has an invalid subsystem field boundary"}}};
}
bool subsystem_malformed = false;
const auto subsystem_device = parse_hex_at(text, first_digit, subsystem_malformed);
const auto subsystem_vendor = parse_hex_at(text, first_digit + 4, subsystem_malformed);
if (subsystem_malformed || !subsystem_device || !subsystem_vendor) {
return Result<HardwareIdentity>{{Error{
ErrorCode::invalid_argument,
"PCI hardware ID has a malformed subsystem field"}}};
}
identity.subsystem_device_id = *subsystem_device;
identity.subsystem_vendor_id = *subsystem_vendor;
}
return Result<HardwareIdentity>{{identity}};
}
Result<PciBusAddress> parse_windows_pci_address(
std::uint32_t bus_number,
std::uint32_t address) {
const auto device = address >> 16;
const auto function = address & 0xFFFFu;
if (bus_number > 0xFFu || device > 0x1Fu || function > 0x07u) {
return Result<PciBusAddress>{{Error{
ErrorCode::invalid_argument,
"Windows PCI bus/device/function properties exceed PCI limits"}}};
}
return Result<PciBusAddress>{{PciBusAddress{
static_cast<std::uint8_t>(bus_number),
static_cast<std::uint8_t>(device),
static_cast<std::uint8_t>(function)}}};
}
}
namespace pseries {
namespace {
constexpr std::uint16_t kConventionalConfigSize = 256;
Result<PcieLinkInformation> capability_error(ErrorCode code, const char* message) {
return Result<PcieLinkInformation>{{Error{code, message}}};
}
std::optional<LinkGeneration> decode_generation(std::uint32_t encoded) noexcept {
switch (encoded) {
case 1:
return LinkGeneration::gen1;
case 2:
return LinkGeneration::gen2;
case 3:
return LinkGeneration::gen3;
case 4:
return LinkGeneration::gen4;
case 5:
return LinkGeneration::gen5;
default:
return std::nullopt;
}
}
std::optional<LinkWidth> decode_width(std::uint32_t encoded) noexcept {
switch (encoded) {
case 1:
case 2:
case 4:
case 8:
case 12:
case 16:
case 32:
return LinkWidth{static_cast<std::uint8_t>(encoded)};
default:
return std::nullopt;
}
}
}
Result<PcieLinkInformation> decode_pcie_link_registers(
std::uint32_t link_capability,
std::uint32_t link_status) {
const auto maximum_generation = decode_generation(link_capability & 0x0Fu);
const auto maximum_width = decode_width((link_capability >> 4) & 0x3Fu);
const auto current_generation = decode_generation(link_status & 0x0Fu);
const auto current_width = decode_width((link_status >> 4) & 0x3Fu);
if (!maximum_generation || !maximum_width ||
!current_generation || !current_width) {
return Result<PcieLinkInformation>{{Error{
ErrorCode::unsupported,
"PCIe Link Capability or Link Status contains a reserved speed or width"}}};
}
return Result<PcieLinkInformation>{{PcieLinkInformation{
*current_generation,
*current_width,
*maximum_generation,
*maximum_width,
(link_status & (1u << 11)) != 0
? LinkTrainingState::training
: LinkTrainingState::stable}}};
}
Result<PcieLinkInformation> read_pcie_link_information(
const PciConfigDwordReader& read_config_dword) {
if (!read_config_dword) {
return capability_error(
ErrorCode::invalid_argument,
"PCI configuration reader is empty");
}
const auto status = read_config_dword(0x04);
if (!status.has_value()) {
return Result<PcieLinkInformation>{{status.error()}};
}
if ((status.get() & (1u << 20)) == 0) {
return capability_error(
ErrorCode::unsupported,
"PCI device does not advertise a standard capability list");
}
const auto header = read_config_dword(0x0C);
if (!header.has_value()) {
return Result<PcieLinkInformation>{{header.error()}};
}
const auto header_type = (header.get() >> 16) & 0x7Fu;
if (header_type > 1) {
return capability_error(
ErrorCode::unsupported,
"PCI header type does not use a standard capability pointer");
}
const auto pointer_register = read_config_dword(0x34);
if (!pointer_register.has_value()) {
return Result<PcieLinkInformation>{{pointer_register.error()}};
}
auto capability_offset = static_cast<std::uint16_t>(pointer_register.get() & 0xFFu);
if (capability_offset == 0) {
return capability_error(
ErrorCode::unsupported,
"PCI device has no standard capabilities");
}
std::array<bool, kConventionalConfigSize / 4> visited{};
for (std::size_t count = 0; capability_offset != 0; ++count) {
if (count >= visited.size() ||
capability_offset < 0x40 ||
capability_offset > 0xFC ||
(capability_offset & 0x03u) != 0) {
return capability_error(
ErrorCode::invalid_configuration,
"PCI capability list contains an invalid offset");
}
const auto slot = capability_offset / 4;
if (visited[slot]) {
return capability_error(
ErrorCode::invalid_configuration,
"PCI capability list contains a cycle");
}
visited[slot] = true;
const auto capability = read_config_dword(capability_offset);
if (!capability.has_value()) {
return Result<PcieLinkInformation>{{capability.error()}};
}
const auto capability_id = capability.get() & 0xFFu;
const auto next_offset = static_cast<std::uint16_t>(
(capability.get() >> 8) & 0xFFu);
if (capability_id == 0x10) {
if (capability_offset > 0xEC ||
capability_offset + 0x30 > 0xFF) {
return capability_error(
ErrorCode::invalid_configuration,
"PCIe capability extends beyond conventional configuration space");
}
const auto link_capability = read_config_dword(
static_cast<std::uint16_t>(capability_offset + 0x0C));
if (!link_capability.has_value()) {
return Result<PcieLinkInformation>{{link_capability.error()}};
}
const auto link_control_status = read_config_dword(
static_cast<std::uint16_t>(capability_offset + 0x10));
if (!link_control_status.has_value()) {
return Result<PcieLinkInformation>{{link_control_status.error()}};
}
auto information = decode_pcie_link_registers(
link_capability.get(),
link_control_status.get() >> 16);
if (!information.has_value()) {
return information;
}
information.get().capability_offset = capability_offset;
information.get().link_control_offset =
static_cast<std::uint16_t>(capability_offset + 0x10);
information.get().link_control_2_offset =
static_cast<std::uint16_t>(capability_offset + 0x30);
return information;
}
if (next_offset != 0 &&
(next_offset < 0x40 ||
next_offset > 0xFC ||
(next_offset & 0x03u) != 0)) {
return capability_error(
ErrorCode::invalid_configuration,
"PCI capability list contains an invalid next offset");
}
capability_offset = next_offset;
}
return capability_error(
ErrorCode::unsupported,
"PCIe Link capability not found");
}
}
namespace pseries {
namespace {
constexpr std::size_t kMcfgHeaderSize = 44;
constexpr std::size_t kAllocationSize = 16;
constexpr std::uint64_t kBytesPerBus = 1ull << 20;
constexpr std::uint16_t kConfigSpaceSize = 4096;
std::uint16_t read_u16(std::span<const std::uint8_t> bytes, std::size_t offset) noexcept {
return static_cast<std::uint16_t>(
static_cast<std::uint16_t>(bytes[offset]) |
(static_cast<std::uint16_t>(bytes[offset + 1]) << 8));
}
std::uint32_t read_u32(std::span<const std::uint8_t> bytes, std::size_t offset) noexcept {
std::uint32_t value = 0;
for (std::size_t index = 0; index < 4; ++index) {
value |= static_cast<std::uint32_t>(bytes[offset + index]) << (index * 8);
}
return value;
}
std::uint64_t read_u64(std::span<const std::uint8_t> bytes, std::size_t offset) noexcept {
std::uint64_t value = 0;
for (std::size_t index = 0; index < 8; ++index) {
value |= static_cast<std::uint64_t>(bytes[offset + index]) << (index * 8);
}
return value;
}
bool has_valid_checksum(std::span<const std::uint8_t> table) noexcept {
std::uint8_t sum = 0;
for (const auto byte : table) {
sum = static_cast<std::uint8_t>(sum + byte);
}
return sum == 0;
}
bool is_valid_allocation(const McfgAllocation& allocation) noexcept {
if (allocation.start_bus > allocation.end_bus ||
(allocation.base_address & (kBytesPerBus - 1)) != 0) {
return false;
}
const auto bus_count = static_cast<std::uint64_t>(
allocation.end_bus - allocation.start_bus + 1);
const auto region_size = bus_count * kBytesPerBus;
return allocation.base_address <=
std::numeric_limits<std::uint64_t>::max() - (region_size - 1);
}
bool bus_ranges_overlap(
const McfgAllocation& first,
const McfgAllocation& second) noexcept {
return first.segment == second.segment &&
first.start_bus <= second.end_bus &&
second.start_bus <= first.end_bus;
}
Error configuration_error(std::string message) {
return Error{ErrorCode::invalid_configuration, std::move(message)};
}
}
Result<std::vector<McfgAllocation>> parse_mcfg_table(
std::span<const std::uint8_t> table) {
if (table.size() < kMcfgHeaderSize) {
return Result<std::vector<McfgAllocation>>{{configuration_error(
"ACPI MCFG table is shorter than its fixed header")}};
}
if (table[0] != 'M' || table[1] != 'C' || table[2] != 'F' || table[3] != 'G') {
return Result<std::vector<McfgAllocation>>{{configuration_error(
"ACPI table signature is not MCFG")}};
}
if (read_u32(table, 4) != table.size()) {
return Result<std::vector<McfgAllocation>>{{configuration_error(
"ACPI MCFG length does not match the supplied table")}};
}
if ((table.size() - kMcfgHeaderSize) % kAllocationSize != 0) {
return Result<std::vector<McfgAllocation>>{{configuration_error(
"ACPI MCFG table has a truncated allocation entry")}};
}
if (!has_valid_checksum(table)) {
return Result<std::vector<McfgAllocation>>{{configuration_error(
"ACPI MCFG checksum is invalid")}};
}
for (std::size_t offset = 36; offset < kMcfgHeaderSize; ++offset) {
if (table[offset] != 0) {
return Result<std::vector<McfgAllocation>>{{configuration_error(
"ACPI MCFG reserved header bytes must be zero")}};
}
}
std::vector<McfgAllocation> allocations;
allocations.reserve((table.size() - kMcfgHeaderSize) / kAllocationSize);
for (std::size_t offset = kMcfgHeaderSize; offset < table.size();
offset += kAllocationSize) {
const McfgAllocation allocation{
read_u64(table, offset),
read_u16(table, offset + 8),
table[offset + 10],
table[offset + 11]};
if (read_u32(table, offset + 12) != 0) {
return Result<std::vector<McfgAllocation>>{{configuration_error(
"ACPI MCFG allocation reserved field must be zero")}};
}
if (!is_valid_allocation(allocation)) {
return Result<std::vector<McfgAllocation>>{{configuration_error(
"ACPI MCFG allocation has an invalid base address or bus range")}};
}
for (const auto& existing : allocations) {
if (bus_ranges_overlap(existing, allocation)) {
return Result<std::vector<McfgAllocation>>{{configuration_error(
"ACPI MCFG allocations overlap within a PCI segment")}};
}
}
allocations.push_back(allocation);
}
return Result<std::vector<McfgAllocation>>{{std::move(allocations)}};
}
Result<PciBdf> resolve_mcfg_bdf(
std::span<const McfgAllocation> allocations,
const PciBusAddress& bus_address) {
const PciBdf candidate{0, bus_address.bus, bus_address.device, bus_address.function};
if (!candidate.is_valid()) {
return Result<PciBdf>{{Error{
ErrorCode::invalid_argument,
"PnP PCI device/function address is outside PCI limits"}}};
}
std::optional<PciBdf> resolved;
for (const auto& allocation : allocations) {
if (bus_address.bus < allocation.start_bus ||
bus_address.bus > allocation.end_bus) {
continue;
}
if (!is_valid_allocation(allocation)) {
return Result<PciBdf>{{configuration_error(
"Matching MCFG allocation has an invalid base address or bus range")}};
}
if (resolved) {
return Result<PciBdf>{{configuration_error(
"PnP bus location matches multiple PCI segments")}};
}
resolved = PciBdf{
allocation.segment,
bus_address.bus,
bus_address.device,
bus_address.function};
}
if (!resolved) {
return Result<PciBdf>{{configuration_error(
"No MCFG allocation covers the PnP bus location")}};
}
return Result<PciBdf>{*resolved};
}
Result<std::uint64_t> pci_ecam_address(
std::span<const McfgAllocation> allocations,
const PciBdf& bdf,
std::uint16_t register_offset,
std::uint8_t access_width) {
if (!bdf.is_valid()) {
return Result<std::uint64_t>{{Error{
ErrorCode::invalid_argument,
"PCI BDF is outside device or function limits"}}};
}
if (access_width != 1 && access_width != 2 && access_width != 4) {
return Result<std::uint64_t>{{Error{
ErrorCode::invalid_argument,
"PCI configuration access width must be 1, 2, or 4 bytes"}}};
}
if (register_offset >= kConfigSpaceSize ||
register_offset % access_width != 0 ||
access_width > kConfigSpaceSize - register_offset) {
return Result<std::uint64_t>{{Error{
ErrorCode::invalid_argument,
"PCI configuration access is unaligned or outside the 4-KiB space"}}};
}
const McfgAllocation* match = nullptr;
for (const auto& allocation : allocations) {
if (allocation.segment != bdf.domain ||
bdf.bus < allocation.start_bus ||
bdf.bus > allocation.end_bus) {
continue;
}
if (match != nullptr) {
return Result<std::uint64_t>{{configuration_error(
"PCI BDF matches multiple MCFG allocations")}};
}
if (!is_valid_allocation(allocation)) {
return Result<std::uint64_t>{{configuration_error(
"Matching MCFG allocation has an invalid base address or bus range")}};
}
match = &allocation;
}
if (match == nullptr) {
return Result<std::uint64_t>{{configuration_error(
"No MCFG allocation covers the requested PCI BDF")}};
}
const auto bus_offset =
static_cast<std::uint64_t>(bdf.bus - match->start_bus) * kBytesPerBus;
const auto device_offset = static_cast<std::uint64_t>(bdf.device) << 15;
const auto function_offset = static_cast<std::uint64_t>(bdf.function) << 12;
return Result<std::uint64_t>{{
match->base_address + bus_offset + device_offset + function_offset + register_offset}};
}
}
namespace pseries {
const char* p104_profile_name(P104Profile profile) noexcept {
switch (profile) {
case P104Profile::gen1_4x:
return "4x1";
case P104Profile::gen1_8x:
return "8x1";
case P104Profile::gen1_16x:
return "16x1";
case P104Profile::gen2_4x:
return "4x2";
case P104Profile::gen2_8x:
return "8x2";
case P104Profile::gen2_16x:
return "16x2";
}
return "unknown";
}
Result<P104Profile> parse_p104_profile(std::string_view name) noexcept {
if (name == "4x1" || name == "4x1.0" || name == "4x1.1" ||
name == "4x1,0" || name == "4x1,1") {
return Result<P104Profile>{P104Profile::gen1_4x};
}
if (name == "8x1" || name == "8x1.0" || name == "8x1.1" ||
name == "8x1,0" || name == "8x1,1") {
return Result<P104Profile>{P104Profile::gen1_8x};
}
if (name == "16x1" || name == "16x1.0" || name == "16x1.1" ||
name == "16x1,0" || name == "16x1,1") {
return Result<P104Profile>{P104Profile::gen1_16x};
}
if (name == "4x2" || name == "4x2.0" || name == "4x2,0") {
return Result<P104Profile>{P104Profile::gen2_4x};
}
if (name == "8x2" || name == "8x2.0" || name == "8x2,0") {
return Result<P104Profile>{P104Profile::gen2_8x};
}
if (name == "16x2" || name == "16x2.0" || name == "16x2,0") {
return Result<P104Profile>{P104Profile::gen2_16x};
}
return Result<P104Profile>{{Error{
ErrorCode::invalid_configuration,
"Profile must use x4, x8, or x16 at Gen1 or Gen2"}}};
}
Result<std::uint8_t> p104_profile_lanes(P104Profile profile) noexcept {
switch (profile) {
case P104Profile::gen1_4x:
case P104Profile::gen2_4x:
return Result<std::uint8_t>{std::uint8_t{4}};
case P104Profile::gen1_8x:
case P104Profile::gen2_8x:
return Result<std::uint8_t>{std::uint8_t{8}};
case P104Profile::gen1_16x:
case P104Profile::gen2_16x:
return Result<std::uint8_t>{std::uint8_t{16}};
}
return Result<std::uint8_t>{{Error{
ErrorCode::invalid_configuration,
"Unknown P104 profile"}}};
}
Result<LinkGeneration> p104_profile_generation(P104Profile profile) noexcept {
switch (profile) {
case P104Profile::gen1_4x:
case P104Profile::gen1_8x:
case P104Profile::gen1_16x:
return Result<LinkGeneration>{LinkGeneration::gen1};
case P104Profile::gen2_4x:
case P104Profile::gen2_8x:
case P104Profile::gen2_16x:
return Result<LinkGeneration>{LinkGeneration::gen2};
}
return Result<LinkGeneration>{{Error{
ErrorCode::invalid_configuration,
"Unknown P104 profile"}}};
}
Result<P104Profile> make_p104_profile(
LinkGeneration generation,
std::uint8_t lanes) noexcept {
if (generation == LinkGeneration::gen1) {
switch (lanes) {
case 4:
return Result<P104Profile>{P104Profile::gen1_4x};
case 8:
return Result<P104Profile>{P104Profile::gen1_8x};
case 16:
return Result<P104Profile>{P104Profile::gen1_16x};
default:
break;
}
}
if (generation == LinkGeneration::gen2) {
switch (lanes) {
case 4:
return Result<P104Profile>{P104Profile::gen2_4x};
case 8:
return Result<P104Profile>{P104Profile::gen2_8x};
case 16:
return Result<P104Profile>{P104Profile::gen2_16x};
default:
break;
}
}
return Result<P104Profile>{{Error{
ErrorCode::invalid_configuration,
"Width must be 4, 8, or 16 lanes at Gen1 or Gen2"}}};
}
Result<P104ServiceProfile> parse_p104_service_profile(
std::string_view text) noexcept {
P104ServiceProfile result{};
bool schema_seen = false;
bool profile_seen = false;
bool decorative_seen = false;
while (!text.empty()) {
const std::size_t newline = text.find('\n');
std::string_view line = text.substr(0, newline);
if (newline == std::string_view::npos) {
text = {};
} else {
text.remove_prefix(newline + 1);
}
while (!line.empty() && (line.back() == '\r' || line.back() == ' ')) {
line.remove_suffix(1);
}
if (line.empty() || line.front() == '#') {
continue;
}
const std::size_t equals = line.find('=');
if (equals == std::string_view::npos) {
return Result<P104ServiceProfile>{{Error{
ErrorCode::invalid_configuration,
"Profile entry is missing '='"}}};
}
const std::string_view key = line.substr(0, equals);
const std::string_view value = line.substr(equals + 1);
if (key == "schema_version") {
schema_seen = true;
if (value != "2") {
return Result<P104ServiceProfile>{{Error{
ErrorCode::invalid_configuration,
"Unsupported profile schema"}}};
}
result.schema_version = 2;
} else if (key == "profile") {
profile_seen = true;
const auto parsed_profile = parse_p104_profile(value);
if (!parsed_profile.has_value()) {
return Result<P104ServiceProfile>{{parsed_profile.error()}};
}
result.profile = parsed_profile.get();
} else if (key == "decorative_x16") {
decorative_seen = true;
if (value == "true") {
result.decorative_x16 = true;
} else if (value == "false") {
result.decorative_x16 = false;
} else {
return Result<P104ServiceProfile>{{Error{
ErrorCode::invalid_configuration,
"Set decorative_x16 to true or false"}}};
}
} else if (key == "driver_path") {
result.driver_path = std::string(value);
} else {
return Result<P104ServiceProfile>{{Error{
ErrorCode::invalid_configuration,
"Unknown profile configuration key"}}};
}
}
if (!schema_seen || !profile_seen || !decorative_seen) {
return Result<P104ServiceProfile>{{Error{
ErrorCode::invalid_configuration,
"Required profile values are missing"}}};
}
if (!result.decorative_x16) {
return Result<P104ServiceProfile>{{Error{
ErrorCode::invalid_configuration,
"This build always declares x16, so decorative_x16 must be true"}}};
}
return Result<P104ServiceProfile>{result};
}
Result<std::string> serialize_p104_service_profile(
const P104ServiceProfile& profile) {
if (profile.schema_version != 2 || !profile.decorative_x16) {
return Result<std::string>{{Error{
ErrorCode::invalid_configuration,
"Cannot save an unsupported profile"}}};
}
const auto lanes = p104_profile_lanes(profile.profile);
if (!lanes.has_value()) {
return Result<std::string>{{lanes.error()}};
}
std::string text;
text += "schema_version=2\n";
text += "profile=";
text += p104_profile_name(profile.profile);
text += "\n";
text += "decorative_x16=true\n";
text += "driver_path=";
text += profile.driver_path;
text += "\n";
return Result<std::string>{std::move(text)};
}
}
namespace pseries {
namespace {
constexpr bool is_known_device_id(std::uint16_t device_id) noexcept {
switch (device_id) {
case p104_100_device_id:
case p104_101_device_id:
return true;
default:
return false;
}
}
}
bool is_supported_unlock_gpu(
std::uint16_t vendor_id,
std::uint16_t device_id) noexcept {
return vendor_id == nvidia_vendor_id && is_known_device_id(device_id);
}
bool is_known_p_series_gpu(const HardwareIdentity& identity) noexcept {
return is_supported_unlock_gpu(identity.vendor_id, identity.device_id);
}
}
namespace pseries {
namespace {
constexpr std::uint32_t kGen1BaselineLowBits = 0x00585800u;
constexpr std::uint32_t kSpeedHighMask = 0xE0000000u;
constexpr std::uint32_t kUpstreamLinkControlRelevantMask = 0x50u;
constexpr std::uint32_t kUpstreamLinkControlExpectedBits = 0x40u;
constexpr std::uint32_t kUpstreamLinkControl2SpeedMask = 0x0Fu;
constexpr std::uint32_t kGen1UpstreamLinkControl2Speed = 0x03u;
constexpr std::uint32_t kGen2UpstreamLinkControl2Speed = 0x02u;
bool valid_upstream_capability_offset(std::uint16_t offset) noexcept {
return offset != 0 && offset <= 0xFF && (offset & 0x03u) == 0;
}
bool valid_link_control_2_offset(std::uint16_t offset) noexcept {
return offset >= 0x70 && offset <= 0xFC && (offset & 0x03u) == 0;
}
std::optional<P104TargetProfile> known_profile(std::uint8_t lanes) {
switch (lanes) {
case 4:
return P104TargetProfile{
4,
0x00080000u,
0x20000000u,
0x00040000u,
0x20089000u,
0x20085800u,
true,
true,
0x20545800u,
0x20545801u};
case 8:
return P104TargetProfile{
8,
0x00580000u,
0x40000000u,
0x00080000u,
0x40089000u,
0u,
true,
false,
0x40445800u,
0x40445801u};
case 16:
return P104TargetProfile{
16,
0x00580000u,
0x80000000u,
0x00080000u,
0x80089000u,
0x80085800u,
true,
true,
0x80485800u,
0x80485801u};
default:
return std::nullopt;
}
}
bool pending_gen2_commit_matches_target(
const P104TransactionJournal& journal,
std::uint8_t target_lanes) noexcept {
const auto profile = known_profile(target_lanes);
if (!profile.has_value() || journal.snapshots.size() < 4) {
return false;
}
const auto commit_start = journal.snapshots.size() - 4;
if (!std::all_of(
journal.snapshots.begin(),
journal.snapshots.begin() +
static_cast<std::ptrdiff_t>(commit_start),
[](const JournalRegisterSnapshot& snapshot) {
return snapshot.state == JournalWriteState::applied;
})) {
return false;
}
const auto& gpu_speed = journal.snapshots[commit_start];
const auto& upstream_speed = journal.snapshots[commit_start + 1];
const auto& bar0_commit = journal.snapshots[commit_start + 2];
const auto& gpu_speed_verify = journal.snapshots[commit_start + 3];
return gpu_speed.kind == JournalRegisterKind::gpu_config &&
platform::detail::valid_gpu_link_control_2_snapshot_width(
gpu_speed.width) &&
valid_link_control_2_offset(
static_cast<std::uint16_t>(gpu_speed.offset)) &&
gpu_speed.state == JournalWriteState::pending &&
gpu_speed.intended == 0x0002 &&
upstream_speed.kind == JournalRegisterKind::upstream_config &&
upstream_speed.width == 1 &&
valid_upstream_capability_offset(
static_cast<std::uint16_t>(upstream_speed.offset)) &&
upstream_speed.state == JournalWriteState::pending &&
(upstream_speed.intended & kUpstreamLinkControl2SpeedMask) ==
kGen2UpstreamLinkControl2Speed &&
bar0_commit.kind == JournalRegisterKind::gpu_bar0 &&
bar0_commit.offset == 0x8C040 &&
bar0_commit.width == 4 &&
bar0_commit.state == JournalWriteState::pending &&
bar0_commit.intended == profile->speed_commit &&
gpu_speed_verify.kind == JournalRegisterKind::gpu_config &&
gpu_speed_verify.offset == gpu_speed.offset &&
gpu_speed_verify.width == gpu_speed.width &&
gpu_speed_verify.state == JournalWriteState::pending &&
gpu_speed_verify.before == gpu_speed_verify.intended &&
gpu_speed_verify.intended == 0x0002;
}
JournalRegisterSnapshot snapshot(
JournalRegisterKind kind,
std::uint32_t offset,
std::uint8_t width,
std::uint32_t before,
std::uint32_t intended) {
const std::uint32_t mask = width == 1
? 0xFFu
: (width == 2 ? 0xFFFFu : 0xFFFFFFFFu);
return JournalRegisterSnapshot{
kind,
offset,
width,
JournalWriteState::planned,
before & mask,
intended & mask};
}
Error unsafe_state(std::string message) {
return Error{ErrorCode::invalid_recovery_state, std::move(message)};
}
}
Result<P104TargetSelection> resolve_p104_target_selection(
std::uint8_t requested_lanes,
std::uint8_t gpu_maximum_lanes,
std::uint8_t upstream_maximum_lanes) {
if (gpu_maximum_lanes == 0 || upstream_maximum_lanes == 0) {
return Result<P104TargetSelection>{{unsafe_state(
"GPU or upstream maximum link width is unavailable")}};
}
const auto ceiling = std::min(gpu_maximum_lanes, upstream_maximum_lanes);
const auto lanes = requested_lanes == 0 ? ceiling : requested_lanes;
const auto profile = known_profile(lanes);
if (!profile.has_value()) {
return Result<P104TargetSelection>{{unsafe_state(
"P104 unlock supports target widths x4, x8, and x16 only")}};
}
const auto accepted_lanes = static_cast<std::uint8_t>(std::min(lanes, ceiling));
return Result<P104TargetSelection>{P104TargetSelection{*profile, accepted_lanes}};
}
Result<std::vector<JournalRegisterSnapshot>> build_p104_policy_and_width_plan(
const P104InitialRegisters& registers,
std::uint8_t target_lanes,
LinkGeneration target_generation,
bool include_width_phase) {
const auto profile = known_profile(target_lanes);
if (!profile.has_value()) {
return Result<std::vector<JournalRegisterSnapshot>>{{unsafe_state(
"P104 unlock supports target widths x4, x8, and x16 only")}};
}
if (!is_p104_link_config_value_legal(registers.bar0_8c040)) {
return Result<std::vector<JournalRegisterSnapshot>>{{unsafe_state(
"P104 link policy register has an unsafe width-field combination")}};
}
if (target_generation != LinkGeneration::gen1 &&
target_generation != LinkGeneration::gen2) {
return Result<std::vector<JournalRegisterSnapshot>>{{unsafe_state(
"P104 unlock targets Gen1 or Gen2 only")}};
}
if (!valid_upstream_capability_offset(
registers.upstream_link_control_offset) ||
!valid_upstream_capability_offset(
registers.upstream_link_control_2_offset)) {
return Result<std::vector<JournalRegisterSnapshot>>{{unsafe_state(
"Upstream PCIe capability offsets are outside conventional config space")}};
}
if ((registers.upstream_link_control & kUpstreamLinkControlRelevantMask) !=
kUpstreamLinkControlExpectedBits) {
return Result<std::vector<JournalRegisterSnapshot>>{{unsafe_state(
"Upstream link control is not in the expected enabled state")}};
}
const std::uint32_t link_control_preserved =
registers.upstream_link_control & ~kUpstreamLinkControlRelevantMask;
const std::uint32_t link_control_compliance =
link_control_preserved | kUpstreamLinkControlRelevantMask;
const std::uint32_t link_control_restore =
link_control_preserved | kUpstreamLinkControlExpectedBits;
std::uint32_t policy_intent = 0;
if (target_generation == LinkGeneration::gen1) {
const auto restored = build_p104_gen1_policy_value(target_lanes);
if (!restored.has_value()) {
return Result<std::vector<JournalRegisterSnapshot>>{{restored.error()}};
}
policy_intent = restored.get();
} else {
policy_intent =
(registers.bar0_8c040 &
~(kP104LinkConfigWidthMask | profile->policy_clear_mask)) |
profile->policy_high_value |
profile->policy_aux_or;
}
std::vector<JournalRegisterSnapshot> plan;
plan.reserve(
include_width_phase && profile->has_width_phase
? (profile->has_width_finish ? 11 : 10)
: 1);
plan.push_back(snapshot(
JournalRegisterKind::gpu_bar0,
0x8C040,
4,
registers.bar0_8c040,
policy_intent));
if (!include_width_phase || !profile->has_width_phase) {
return Result<std::vector<JournalRegisterSnapshot>>{std::move(plan)};
}
plan.push_back(snapshot(
JournalRegisterKind::upstream_config,
0x3E,
2,
registers.upstream_3e,
0x0040));
plan.push_back(snapshot(
JournalRegisterKind::upstream_config,
0x3E,
2,
0x0040,
0x0000));
plan.push_back(snapshot(
JournalRegisterKind::gpu_config,
0x10,
4,
registers.gpu_10,
registers.gpu_10));
plan.push_back(snapshot(
JournalRegisterKind::gpu_config,
0x04,
2,
registers.gpu_04,
0x0002));
plan.push_back(snapshot(
JournalRegisterKind::gpu_bar0,
0x8C040,
4,
policy_intent,
profile->width_value));
if (profile->has_width_finish) {
plan.push_back(snapshot(
JournalRegisterKind::gpu_bar0,
0x8C040,
4,
profile->width_value,
profile->width_finish_value));
}
plan.push_back(snapshot(
JournalRegisterKind::gpu_config,
0x04,
2,
0x0002,
0x0000));
plan.push_back(snapshot(
JournalRegisterKind::upstream_config,
registers.upstream_link_control_offset,
1,
registers.upstream_link_control,
link_control_compliance));
plan.push_back(snapshot(
JournalRegisterKind::upstream_config,
registers.upstream_link_control_offset,
1,
link_control_compliance,
link_control_restore));
plan.push_back(snapshot(
JournalRegisterKind::gpu_config,
0x10,
4,
registers.gpu_10,
0x00000000));
return Result<std::vector<JournalRegisterSnapshot>>{std::move(plan)};
}
Result<std::vector<JournalRegisterSnapshot>> build_p104_speed_plan(
const P104SpeedRegisters& registers,
std::uint8_t target_lanes,
LinkGeneration target_generation) {
const auto profile = known_profile(target_lanes);
if (!profile.has_value()) {
return Result<std::vector<JournalRegisterSnapshot>>{{unsafe_state(
"P104 unlock supports target widths x4, x8, and x16 only")}};
}
if (!is_p104_link_config_value_legal(registers.bar0_8c040)) {
return Result<std::vector<JournalRegisterSnapshot>>{{unsafe_state(
"P104 width phase left an unsafe 0x8C040 value (0x8C040=" +
std::to_string(registers.bar0_8c040) + ")")}};
}
if (!valid_upstream_capability_offset(
registers.upstream_link_control_2_offset) ||
!valid_link_control_2_offset(
registers.gpu_link_control_2_offset) ||
!platform::detail::valid_gpu_link_control_2_snapshot_width(
registers.gpu_link_control_2_width)) {
return Result<std::vector<JournalRegisterSnapshot>>{{unsafe_state(
"GPU or upstream Link Control 2 offset is outside conventional config space")}};
}
std::uint32_t pre_commit = 0;
std::uint32_t commit = 0;
std::uint32_t gpu_a8_intended = 0x0002;
std::uint32_t upstream_speed_bits = kGen2UpstreamLinkControl2Speed;
std::uint32_t bar0_88610 = 0x00000001;
std::uint32_t bar0_8841c = 0xC0B42D00;
std::uint32_t bar0_8872c = 0x00000006;
if (target_generation == LinkGeneration::gen1) {
const auto restored = build_p104_gen1_policy_value(target_lanes);
if (!restored.has_value()) {
return Result<std::vector<JournalRegisterSnapshot>>{{restored.error()}};
}
pre_commit = restored.get() | 0x1u;
commit = restored.get() | 0x1u;
gpu_a8_intended = 0x0001;
upstream_speed_bits = kGen1UpstreamLinkControl2Speed;
bar0_88610 = 0x00000000;
bar0_8841c = 0xC0B40500;
bar0_8872c = 0x00000000;
} else if (target_generation == LinkGeneration::gen2) {
if ((registers.bar0_8c040 & kSpeedHighMask) != profile->policy_high_value) {
return Result<std::vector<JournalRegisterSnapshot>>{{unsafe_state(
"P104 width phase left an unexpected armed policy state (0x8C040=" +
std::to_string(registers.bar0_8c040) + ")")}};
}
pre_commit = profile->speed_pre_commit;
commit = profile->speed_commit;
} else {
return Result<std::vector<JournalRegisterSnapshot>>{{unsafe_state(
"P104 unlock targets Gen1 or Gen2 only")}};
}
const std::uint32_t upstream_link_control_2 =
(registers.upstream_link_control_2 & ~kUpstreamLinkControl2SpeedMask) |
upstream_speed_bits;
std::vector<JournalRegisterSnapshot> plan;
plan.reserve(8);
plan.push_back(snapshot(
JournalRegisterKind::gpu_bar0,
0x88610,
4,
registers.bar0_88610,
bar0_88610));
plan.push_back(snapshot(
JournalRegisterKind::gpu_bar0,
0x8841C,
4,
registers.bar0_8841c,
bar0_8841c));
plan.push_back(snapshot(
JournalRegisterKind::gpu_bar0,
0x8872C,
4,
registers.bar0_8872c,
bar0_8872c));
plan.push_back(snapshot(
JournalRegisterKind::gpu_bar0,
0x8C040,
4,
registers.bar0_8c040,
pre_commit));
plan.push_back(snapshot(
JournalRegisterKind::gpu_config,
registers.gpu_link_control_2_offset,
registers.gpu_link_control_2_width,
registers.gpu_link_control_2,
gpu_a8_intended));
plan.push_back(snapshot(
JournalRegisterKind::upstream_config,
registers.upstream_link_control_2_offset,
1,
registers.upstream_link_control_2,
upstream_link_control_2));
plan.push_back(snapshot(
JournalRegisterKind::gpu_bar0,
0x8C040,
4,
pre_commit,
commit));
plan.push_back(snapshot(
JournalRegisterKind::gpu_config,
registers.gpu_link_control_2_offset,
registers.gpu_link_control_2_width,
gpu_a8_intended,
gpu_a8_intended));
return Result<std::vector<JournalRegisterSnapshot>>{std::move(plan)};
}
Result<std::uint32_t> build_p104_gen1_policy_value(std::uint8_t lanes) {
std::uint32_t width_value = 0;
switch (lanes) {
case 4:
width_value = kP104LinkConfigBit29;
break;
case 8:
width_value = kP104LinkConfigBit30;
break;
case 16:
width_value = kP104DecorativeX16Value;
break;
default:
return Result<std::uint32_t>{{Error{
ErrorCode::invalid_configuration,
"Gen1 policy width must be 4, 8, or 16 lanes"}}};
}
const auto value = width_value | kGen1BaselineLowBits;
if (!is_p104_link_config_value_legal(value)) {
return Result<std::uint32_t>{{Error{
ErrorCode::invalid_configuration,
"Gen1 policy value has an unsafe width-field combination"}}};
}
return Result<std::uint32_t>{value};
}
bool is_p104_link_config_value_legal(std::uint32_t value) noexcept {
const auto width_bits = value & kP104LinkConfigWidthBits;
return width_bits == kP104LinkConfigBit29 ||
width_bits == kP104LinkConfigBit30 ||
width_bits == kP104DecorativeX16Value;
}
Result<std::uint32_t> build_p104_declaration_value(
std::uint32_t current,
std::uint8_t lanes) {
if (!is_p104_link_config_value_legal(current)) {
return Result<std::uint32_t>{{Error{
ErrorCode::invalid_recovery_state,
"Current 0x8C040 value has an unsafe width-field combination"}}};
}
std::uint32_t width_value = 0;
switch (lanes) {
case 4:
width_value = kP104LinkConfigBit29;
break;
case 8:
width_value = kP104LinkConfigBit30;
break;
case 16:
width_value = kP104DecorativeX16Value;
break;
default:
return Result<std::uint32_t>{{Error{
ErrorCode::invalid_configuration,
"Declaration width must be 4, 8, or 16 lanes"}}};
}
const std::uint32_t intended =
(current & ~kP104LinkConfigWidthMask) | width_value;
if (!is_p104_link_config_value_legal(intended)) {
return Result<std::uint32_t>{{Error{
ErrorCode::invalid_configuration,
"Declaration value has an unsafe width-field combination"}}};
}
return Result<std::uint32_t>{intended};
}
Result<std::uint32_t> build_p104_decorative_x16_value(std::uint32_t current) {
return build_p104_declaration_value(current, 16);
}
}
namespace pseries {
namespace {
std::uint32_t crc32(std::span<const std::uint8_t> bytes) noexcept {
std::uint32_t value = 0xFFFFFFFFu;
for (const auto byte : bytes) {
value ^= byte;
for (unsigned bit = 0; bit < 8; ++bit) {
value = (value >> 1) ^ ((value & 1u) != 0 ? 0xEDB88320u : 0u);
}
}
return ~value;
}
std::uint32_t read_u32_le(const std::uint8_t* bytes) noexcept {
return static_cast<std::uint32_t>(bytes[0]) |
(static_cast<std::uint32_t>(bytes[1]) << 8) |
(static_cast<std::uint32_t>(bytes[2]) << 16) |
(static_cast<std::uint32_t>(bytes[3]) << 24);
}
using ByteIterator = std::vector<std::uint8_t>::iterator;
void append_u8(ByteIterator& out, std::uint8_t value) {
*out++ = value;
}
void append_u16_le(ByteIterator& out, std::uint16_t value) {
append_u8(out, static_cast<std::uint8_t>(value));
append_u8(out, static_cast<std::uint8_t>(value >> 8));
}
void append_u32_le(ByteIterator& out, std::uint32_t value) {
for (unsigned shift = 0; shift < 32; shift += 8) {
append_u8(out, static_cast<std::uint8_t>(value >> shift));
}
}
void append_u64_le(ByteIterator& out, std::uint64_t value) {
for (unsigned shift = 0; shift < 64; shift += 8) {
append_u8(out, static_cast<std::uint8_t>(value >> shift));
}
}
class ByteReader final {
public:
explicit ByteReader(std::span<const std::uint8_t> bytes) noexcept : bytes_(bytes) {
}
bool read_u8(std::uint8_t& value) noexcept {
if (position_ >= bytes_.size()) {
return false;
}
value = bytes_[position_++];
return true;
}
bool read_u16_le(std::uint16_t& value) noexcept {
std::uint8_t low = 0;
std::uint8_t high = 0;
if (!read_u8(low) || !read_u8(high)) {
return false;
}
value = static_cast<std::uint16_t>(low) |
(static_cast<std::uint16_t>(high) << 8);
return true;
}
bool read_u32_le(std::uint32_t& value) noexcept {
value = 0;
for (unsigned shift = 0; shift < 32; shift += 8) {
std::uint8_t byte = 0;
if (!read_u8(byte)) {
return false;
}
value |= static_cast<std::uint32_t>(byte) << shift;
}
return true;
}
bool read_u64_le(std::uint64_t& value) noexcept {
value = 0;
for (unsigned shift = 0; shift < 64; shift += 8) {
std::uint8_t byte = 0;
if (!read_u8(byte)) {
return false;
}
value |= static_cast<std::uint64_t>(byte) << shift;
}
return true;
}
[[nodiscard]] bool empty() const noexcept {
return position_ == bytes_.size();
}
private:
std::span<const std::uint8_t> bytes_;
std::size_t position_{};
};
constexpr std::uint32_t transaction_journal_magic = 0x31534E50u;
constexpr std::uint32_t transaction_journal_version = 6u;
constexpr std::size_t recovery_header_size = 3 * sizeof(std::uint32_t);
constexpr std::size_t journal_checksum_size = sizeof(std::uint32_t);
constexpr std::size_t maximum_journal_snapshots = 32;
bool valid_phase(P104TransactionPhase phase) noexcept {
return phase >= P104TransactionPhase::prepared &&
phase <= P104TransactionPhase::policy_armed;
}
bool valid_write_state(JournalWriteState state) noexcept {
return state >= JournalWriteState::planned &&
state <= JournalWriteState::restored;
}
bool valid_snapshot(const JournalRegisterSnapshot& snapshot) noexcept {
switch (snapshot.kind) {
case JournalRegisterKind::gpu_config:
return (snapshot.offset == 0x04 && snapshot.width == 2) ||
(snapshot.offset == 0x10 && snapshot.width == 4) ||
(snapshot.offset <= 0xFFFFu &&
valid_link_control_2_offset(
static_cast<std::uint16_t>(snapshot.offset)) &&
platform::detail::valid_gpu_link_control_2_snapshot_width(snapshot.width));
case JournalRegisterKind::upstream_config:
return (snapshot.offset == 0x3E && snapshot.width == 2) ||
(snapshot.width == 1 &&
snapshot.offset >= 0x40 &&
snapshot.offset <= 0xFF &&
(snapshot.offset & 0x03u) == 0);
case JournalRegisterKind::gpu_bar0:
return snapshot.width == 4 &&
(snapshot.offset == 0x88610 ||
snapshot.offset == 0x8841C ||
snapshot.offset == 0x8872C ||
snapshot.offset == 0x8C040);
}
return false;
}
Error invalid_journal(const char* message) {
return Error{ErrorCode::invalid_recovery_state, message};
}
bool is_next_normal_phase(
P104TransactionPhase current,
P104TransactionPhase next) noexcept {
switch (current) {
case P104TransactionPhase::prepared:
return next == P104TransactionPhase::gpu_disabled ||
next == P104TransactionPhase::policy_armed;
case P104TransactionPhase::policy_armed:
return next == P104TransactionPhase::gpu_disabled;
case P104TransactionPhase::gpu_disabled:
return next == P104TransactionPhase::temporary_access;
case P104TransactionPhase::temporary_access:
return next == P104TransactionPhase::width_configured;
case P104TransactionPhase::width_configured:
return next == P104TransactionPhase::link_retrained;
case P104TransactionPhase::link_retrained:
return next == P104TransactionPhase::gpu_enabled;
case P104TransactionPhase::gpu_enabled:
return next == P104TransactionPhase::speed_configured ||
next == P104TransactionPhase::verified;
case P104TransactionPhase::speed_configured:
return next == P104TransactionPhase::verified;
case P104TransactionPhase::verified:
return next == P104TransactionPhase::committed;
default:
return false;
}
}
}
Result<void> validate_transaction_journal(
const P104TransactionJournal& journal) noexcept {
const bool same_bdf =
journal.gpu_bdf.domain == journal.upstream_bdf.domain &&
journal.gpu_bdf.bus == journal.upstream_bdf.bus &&
journal.gpu_bdf.device == journal.upstream_bdf.device &&
journal.gpu_bdf.function == journal.upstream_bdf.function;
const bool valid_gpu_identity = is_known_p_series_gpu(
HardwareIdentity{
journal.gpu_vendor_id,
journal.gpu_device_id,
std::nullopt,
std::nullopt,
std::nullopt});
const bool valid_upstream_identity =
journal.upstream_vendor_id != 0 &&
journal.upstream_vendor_id != 0xFFFF &&
journal.upstream_device_id != 0 &&
journal.upstream_device_id != 0xFFFF;
if (journal.transaction_id == 0 ||
!journal.gpu_bdf.is_valid() ||
!journal.upstream_bdf.is_valid() ||
journal.gpu_bdf.domain != journal.upstream_bdf.domain ||
same_bdf ||
journal.upstream_bdf.bus > journal.gpu_bdf.bus ||
!valid_gpu_identity ||
!valid_upstream_identity) {
return Result<void>{{invalid_journal(
"Transaction journal target is not a valid GPU/upstream bridge pair")}};
}
const auto accepted_width = journal.accepted_width_ceiling.lanes;
if ((journal.initial_generation != LinkGeneration::gen1 &&
journal.initial_generation != LinkGeneration::gen2) ||
(journal.initial_width.lanes != 4 &&
journal.initial_width.lanes != 8 &&
journal.initial_width.lanes != 16) ||
(journal.target_generation != LinkGeneration::gen1 &&
journal.target_generation != LinkGeneration::gen2) ||
(accepted_width != 4 && accepted_width != 8 && accepted_width != 16) ||
!valid_phase(journal.phase)) {
return Result<void>{{invalid_journal(
"Transaction journal link state or phase is unsupported")}};
}
if (journal.snapshots.size() > maximum_journal_snapshots) {
return Result<void>{{invalid_journal(
"Transaction journal contains too many register snapshots")}};
}
bool has_planned_write = false;
bool has_pending_write = false;
bool has_applied_write = false;
bool has_restored_write = false;
for (std::size_t index = 0; index < journal.snapshots.size(); ++index) {
const auto& snapshot = journal.snapshots[index];
if (!valid_snapshot(snapshot)) {
return Result<void>{{invalid_journal(
"Transaction journal contains an unreviewed register")}};
}
if (!valid_write_state(snapshot.state)) {
return Result<void>{{invalid_journal(
"Transaction journal contains an invalid register write state")}};
}
has_planned_write = has_planned_write ||
snapshot.state == JournalWriteState::planned;
has_pending_write = has_pending_write ||
snapshot.state == JournalWriteState::pending;
has_applied_write = has_applied_write ||
snapshot.state == JournalWriteState::applied;
has_restored_write = has_restored_write ||
snapshot.state == JournalWriteState::restored;
const std::uint32_t value_mask = snapshot.width == 1
? 0xFFu
: (snapshot.width == 2 ? 0xFFFFu : 0xFFFFFFFFu);
if ((snapshot.before & ~value_mask) != 0 ||
(snapshot.intended & ~value_mask) != 0) {
return Result<void>{{invalid_journal(
"Transaction journal register value exceeds its access width")}};
}
}
if ((journal.phase == P104TransactionPhase::prepared &&
(has_applied_write || has_restored_write)) ||
((journal.phase == P104TransactionPhase::verified ||
journal.phase == P104TransactionPhase::committed) &&
(has_planned_write || has_pending_write)) ||
(journal.phase == P104TransactionPhase::recovered &&
(has_pending_write || has_applied_write))) {
return Result<void>{{invalid_journal(
"Transaction phase conflicts with register write states")}};
}
return Result<void>{};
}
P104PlanAction p104_plan_action(
bool already_target,
bool target_reached) noexcept {
if (!already_target) {
return P104PlanAction::apply_transaction;
}
return target_reached
? P104PlanAction::already_satisfied
: P104PlanAction::requested_target_unavailable;
}
bool p104_width_target_supported(
const PcieLinkInformation& upstream_link,
std::uint8_t target_lanes) noexcept {
return known_profile(target_lanes).has_value() &&
upstream_link.maximum_width.has_value() &&
upstream_link.maximum_width->lanes >= target_lanes;
}
Result<LinkGeneration> p104_width_only_target_generation(
LinkGeneration current_generation) noexcept {
if (current_generation == LinkGeneration::gen1 ||
current_generation == LinkGeneration::gen2) {
return Result<LinkGeneration>{current_generation};
}
return Result<LinkGeneration>{{unsafe_state(
"Width-only preparation requires a stable Gen1 or Gen2 link")}};
}
Result<LinkGeneration> p104_width_change_transaction_generation(
LinkGeneration current_generation,
std::uint8_t current_lanes,
std::uint8_t target_lanes) noexcept {
if (current_generation != LinkGeneration::gen1 &&
current_generation != LinkGeneration::gen2) {
return Result<LinkGeneration>{{unsafe_state(
"Width changes require a stable Gen1 or Gen2 link")}};
}
if (!known_profile(current_lanes).has_value() ||
!known_profile(target_lanes).has_value()) {
return Result<LinkGeneration>{{unsafe_state(
"Width changes support x4, x8, or x16 only")}};
}
if (current_lanes != target_lanes &&
current_generation == LinkGeneration::gen2) {
return Result<LinkGeneration>{LinkGeneration::gen1};
}
return Result<LinkGeneration>{current_generation};
}
Result<LinkGeneration> p104_width_profile_generation(
LinkGeneration current_generation,
LinkGeneration saved_target_generation) noexcept {
if (current_generation == LinkGeneration::gen2 ||
saved_target_generation == LinkGeneration::gen2) {
return Result<LinkGeneration>{LinkGeneration::gen2};
}
if (current_generation == LinkGeneration::gen1) {
return Result<LinkGeneration>{LinkGeneration::gen1};
}
return Result<LinkGeneration>{{unsafe_state(
"Width profile requires a current Gen1/Gen2 link or a saved Gen2 target")}};
}
bool p104_journal_allows_safe_gen1_recovery(
const P104TransactionJournal& journal,
const PcieLinkInformation& gpu_link,
const PcieLinkInformation& upstream_link,
bool gen2_reapply_requested) noexcept {
const auto valid_width = [](std::uint8_t lanes) {
return lanes == 4 || lanes == 8 || lanes == 16;
};
const auto width = gpu_link.negotiated_width.lanes;
if ((journal.phase != P104TransactionPhase::blocked &&
journal.phase != P104TransactionPhase::recovering) ||
(journal.target_generation != LinkGeneration::gen1 &&
journal.target_generation != LinkGeneration::gen2) ||
(journal.target_generation == LinkGeneration::gen1 &&
!gen2_reapply_requested) ||
journal.snapshots.empty() ||
gpu_link.current_generation != LinkGeneration::gen1 ||
upstream_link.current_generation != LinkGeneration::gen1 ||
gpu_link.training_state != LinkTrainingState::stable ||
upstream_link.training_state != LinkTrainingState::stable ||
!valid_width(width) ||
width != upstream_link.negotiated_width.lanes ||
width > journal.initial_width.lanes ||
width > journal.accepted_width_ceiling.lanes) {
return false;
}
return std::all_of(
journal.snapshots.begin(),
journal.snapshots.end(),
[](const JournalRegisterSnapshot& snapshot) {
return snapshot.state == JournalWriteState::planned ||
snapshot.state == JournalWriteState::restored;
});
}
bool p104_journal_allows_safe_gen2_width_rebase(
const P104TransactionJournal& journal,
const PcieLinkInformation& gpu_link,
const PcieLinkInformation& upstream_link,
std::uint8_t target_lanes,
bool explicit_width_request) noexcept {
const auto current_width = gpu_link.negotiated_width.lanes;
return explicit_width_request &&
journal.phase == P104TransactionPhase::blocked &&
journal.target_generation == LinkGeneration::gen2 &&
!journal.snapshots.empty() &&
validate_transaction_journal(journal).has_value() &&
known_profile(target_lanes).has_value() &&
target_lanes <= journal.accepted_width_ceiling.lanes &&
known_profile(current_width).has_value() &&
target_lanes != current_width &&
gpu_link.current_generation == LinkGeneration::gen2 &&
upstream_link.current_generation == LinkGeneration::gen2 &&
gpu_link.training_state == LinkTrainingState::stable &&
upstream_link.training_state == LinkTrainingState::stable &&
current_width == upstream_link.negotiated_width.lanes;
}
bool p104_journal_allows_safe_gen2_width_completion(
const P104TransactionJournal& journal,
const PcieLinkInformation& gpu_link,
const PcieLinkInformation& upstream_link,
std::uint8_t target_lanes,
bool explicit_width_request) noexcept {
const bool blocked = journal.phase == P104TransactionPhase::blocked;
const bool interrupted_final_commit =
journal.phase == P104TransactionPhase::recovery_required &&
pending_gen2_commit_matches_target(journal, target_lanes);
return explicit_width_request &&
(blocked || interrupted_final_commit) &&
journal.initial_generation == LinkGeneration::gen1 &&
journal.initial_width.lanes < target_lanes &&
journal.target_generation == LinkGeneration::gen2 &&
!journal.snapshots.empty() &&
validate_transaction_journal(journal).has_value() &&
known_profile(target_lanes).has_value() &&
target_lanes <= journal.accepted_width_ceiling.lanes &&
gpu_link.current_generation == LinkGeneration::gen2 &&
upstream_link.current_generation == LinkGeneration::gen2 &&
gpu_link.training_state == LinkTrainingState::stable &&
upstream_link.training_state == LinkTrainingState::stable &&
gpu_link.negotiated_width.lanes == target_lanes &&
upstream_link.negotiated_width.lanes == target_lanes;
}
bool p104_journal_allows_safe_gen2_speed_completion(
const P104TransactionJournal& journal,
const PcieLinkInformation& gpu_link,
const PcieLinkInformation& upstream_link) noexcept {
const auto target_lanes = journal.initial_width.lanes;
const auto profile = known_profile(target_lanes);
if (!profile.has_value() ||
journal.initial_generation != LinkGeneration::gen1 ||
journal.target_generation != LinkGeneration::gen2 ||
journal.accepted_width_ceiling.lanes != target_lanes ||
journal.snapshots.empty() ||
!validate_transaction_journal(journal).has_value() ||
gpu_link.current_generation != LinkGeneration::gen2 ||
upstream_link.current_generation != LinkGeneration::gen2 ||
gpu_link.training_state != LinkTrainingState::stable ||
upstream_link.training_state != LinkTrainingState::stable ||
gpu_link.negotiated_width.lanes != target_lanes ||
upstream_link.negotiated_width.lanes != target_lanes) {
return false;
}
const bool blocked_completed =
journal.phase == P104TransactionPhase::blocked &&
std::all_of(
journal.snapshots.begin(),
journal.snapshots.end(),
[](const JournalRegisterSnapshot& snapshot) {
return snapshot.state == JournalWriteState::applied;
});
const bool interrupted_pending_commit =
journal.phase == P104TransactionPhase::recovery_required &&
pending_gen2_commit_matches_target(journal, target_lanes);
if (!blocked_completed && !interrupted_pending_commit) {
return false;
}
if (blocked_completed) {
bool saw_upstream_commit = false;
bool saw_bar0_commit = false;
bool saw_gpu_verify = false;
for (const auto& snapshot : journal.snapshots) {
if (snapshot.kind == JournalRegisterKind::upstream_config &&
snapshot.offset >= 0x40 &&
snapshot.offset <= 0xFF &&
(snapshot.offset & 3u) == 0 &&
snapshot.width == 1 &&
(snapshot.intended & kUpstreamLinkControl2SpeedMask) ==
kGen2UpstreamLinkControl2Speed) {
saw_upstream_commit = true;
}
if (snapshot.kind == JournalRegisterKind::gpu_bar0 &&
snapshot.offset == 0x8C040 &&
snapshot.width == 4 &&
snapshot.intended == profile->speed_commit) {
saw_bar0_commit = true;
}
if (snapshot.kind == JournalRegisterKind::gpu_config &&
snapshot.offset <= 0xFFFFu &&
valid_link_control_2_offset(
static_cast<std::uint16_t>(snapshot.offset)) &&
platform::detail::valid_gpu_link_control_2_snapshot_width(
snapshot.width) &&
snapshot.before == 0x0002 &&
snapshot.intended == 0x0002) {
saw_gpu_verify = true;
}
}
return saw_upstream_commit && saw_bar0_commit && saw_gpu_verify;
}
return true;
}
bool p104_journal_allows_safe_gen1_width_completion(
const P104TransactionJournal& journal,
const PcieLinkInformation& gpu_link,
const PcieLinkInformation& upstream_link,
std::uint8_t target_lanes,
bool explicit_width_request) noexcept {
return explicit_width_request &&
journal.phase == P104TransactionPhase::blocked &&
journal.target_generation == LinkGeneration::gen1 &&
journal.accepted_width_ceiling.lanes == target_lanes &&
journal.initial_width.lanes != target_lanes &&
!journal.snapshots.empty() &&
validate_transaction_journal(journal).has_value() &&
known_profile(target_lanes).has_value() &&
gpu_link.current_generation == LinkGeneration::gen1 &&
upstream_link.current_generation == LinkGeneration::gen1 &&
gpu_link.training_state == LinkTrainingState::stable &&
upstream_link.training_state == LinkTrainingState::stable &&
gpu_link.negotiated_width.lanes == target_lanes &&
upstream_link.negotiated_width.lanes == target_lanes;
}
bool p104_journal_allows_safe_gen1_width_restart(
const P104TransactionJournal& journal,
const PcieLinkInformation& gpu_link,
const PcieLinkInformation& upstream_link,
std::uint8_t target_lanes,
bool explicit_saved_target) noexcept {
const auto current_width = gpu_link.negotiated_width.lanes;
const bool blocked_with_pending_writes =
journal.phase == P104TransactionPhase::recovery_required &&
std::any_of(
journal.snapshots.begin(),
journal.snapshots.end(),
[](const JournalRegisterSnapshot& snapshot) {
return snapshot.state == JournalWriteState::pending;
});
return explicit_saved_target &&
(journal.phase == P104TransactionPhase::blocked ||
blocked_with_pending_writes) &&
journal.initial_generation == LinkGeneration::gen1 &&
journal.target_generation == LinkGeneration::gen2 &&
!journal.snapshots.empty() &&
validate_transaction_journal(journal).has_value() &&
known_profile(target_lanes).has_value() &&
target_lanes <= journal.accepted_width_ceiling.lanes &&
known_profile(current_width).has_value() &&
current_width < target_lanes &&
current_width <= journal.initial_width.lanes &&
gpu_link.current_generation == LinkGeneration::gen1 &&
upstream_link.current_generation == LinkGeneration::gen1 &&
gpu_link.training_state == LinkTrainingState::stable &&
upstream_link.training_state == LinkTrainingState::stable &&
current_width == upstream_link.negotiated_width.lanes;
}
bool p104_journal_allows_safe_gen1_speed_reapply(
const P104TransactionJournal& journal,
const PcieLinkInformation& gpu_link,
const PcieLinkInformation& upstream_link,
std::uint8_t target_lanes) noexcept {
const auto current_width = gpu_link.negotiated_width.lanes;
return (journal.phase == P104TransactionPhase::blocked ||
journal.phase == P104TransactionPhase::recovery_required) &&
journal.initial_generation == LinkGeneration::gen1 &&
journal.target_generation == LinkGeneration::gen2 &&
!journal.snapshots.empty() &&
validate_transaction_journal(journal).has_value() &&
known_profile(target_lanes).has_value() &&
target_lanes <= journal.accepted_width_ceiling.lanes &&
known_profile(current_width).has_value() &&
current_width == target_lanes &&
gpu_link.current_generation == LinkGeneration::gen1 &&
upstream_link.current_generation == LinkGeneration::gen1 &&
gpu_link.training_state == LinkTrainingState::stable &&
upstream_link.training_state == LinkTrainingState::stable &&
current_width == upstream_link.negotiated_width.lanes;
}
bool p104_journal_register_matches_restored_baseline(
const JournalRegisterSnapshot& snapshot,
std::uint32_t observed_value) noexcept {
if (snapshot.state != JournalWriteState::planned &&
snapshot.state != JournalWriteState::restored) {
return false;
}
const std::uint32_t value_mask = snapshot.width == 1
? 0xFFu
: (snapshot.width == 2 ? 0xFFFFu
: (snapshot.width == 4 ? 0xFFFFFFFFu : 0u));
if (value_mask == 0 ||
(snapshot.before & ~value_mask) != 0 ||
(snapshot.intended & ~value_mask) != 0 ||
(observed_value & ~value_mask) != 0) {
return false;
}
const auto changed_mask =
(snapshot.before ^ snapshot.intended) & value_mask;
return ((observed_value ^ snapshot.before) & ~changed_mask & value_mask) == 0;
}
bool p104_journal_register_matches_transaction_mask(
const JournalRegisterSnapshot& snapshot,
std::uint32_t observed_value,
std::uint32_t expected_value) noexcept {
const std::uint32_t value_mask = snapshot.width == 1
? 0xFFu
: (snapshot.width == 2 ? 0xFFFFu
: (snapshot.width == 4 ? 0xFFFFFFFFu : 0u));
if (value_mask == 0 ||
(snapshot.before & ~value_mask) != 0 ||
(snapshot.intended & ~value_mask) != 0 ||
(observed_value & ~value_mask) != 0 ||
(expected_value & ~value_mask) != 0) {
return false;
}
const auto changed_mask =
(snapshot.before ^ snapshot.intended) & value_mask;
if (((observed_value ^ expected_value) & changed_mask) == 0) {
return true;
}
return snapshot.kind == JournalRegisterKind::gpu_bar0 &&
snapshot.offset == 0x8C040 &&
(expected_value & 0x1u) != 0 &&
((observed_value ^ (expected_value & ~0x1u)) &
(changed_mask & ~0x1u)) == 0;
}
std::uint32_t p104_journal_restore_transaction_mask(
const JournalRegisterSnapshot& snapshot,
std::uint32_t current_value) noexcept {
const std::uint32_t value_mask = snapshot.width == 1
? 0xFFu
: (snapshot.width == 2 ? 0xFFFFu
: (snapshot.width == 4 ? 0xFFFFFFFFu : 0u));
if (value_mask == 0 ||
(snapshot.before & ~value_mask) != 0 ||
(snapshot.intended & ~value_mask) != 0 ||
(current_value & ~value_mask) != 0) {
return current_value;
}
const auto changed_mask =
(snapshot.before ^ snapshot.intended) & value_mask;
return ((current_value & ~changed_mask) |
(snapshot.before & changed_mask)) & value_mask;
}
Result<std::vector<std::uint8_t>> serialize_transaction_journal(
const P104TransactionJournal& journal) {
const auto validation = validate_transaction_journal(journal);
if (!validation.has_value()) {
return Result<std::vector<std::uint8_t>>{{validation.error()}};
}
const auto total_size = recovery_header_size + 32 +
journal.snapshots.size() * 15 + journal_checksum_size;
std::vector<std::uint8_t> bytes(total_size, 0);
auto out = bytes.begin();
append_u32_le(out, transaction_journal_magic);
append_u32_le(out, transaction_journal_version);
const auto payload_size = static_cast<std::uint32_t>(
32 + journal.snapshots.size() * 15 + journal_checksum_size);
append_u32_le(out, payload_size + static_cast<std::uint32_t>(recovery_header_size));
append_u64_le(out, journal.transaction_id);
append_u16_le(out, journal.gpu_bdf.domain);
append_u8(out, journal.gpu_bdf.bus);
append_u8(out, journal.gpu_bdf.device);
append_u8(out, journal.gpu_bdf.function);
append_u16_le(out, journal.upstream_bdf.domain);
append_u8(out, journal.upstream_bdf.bus);
append_u8(out, journal.upstream_bdf.device);
append_u8(out, journal.upstream_bdf.function);
append_u16_le(out, journal.gpu_vendor_id);
append_u16_le(out, journal.gpu_device_id);
append_u16_le(out, journal.upstream_vendor_id);
append_u16_le(out, journal.upstream_device_id);
append_u8(out, static_cast<std::uint8_t>(journal.initial_generation));
append_u8(out, journal.initial_width.lanes);
append_u8(out, static_cast<std::uint8_t>(journal.target_generation));
append_u8(out, journal.accepted_width_ceiling.lanes);
append_u8(out, static_cast<std::uint8_t>(journal.phase));
append_u8(out, static_cast<std::uint8_t>(journal.snapshots.size()));
for (const auto& snapshot : journal.snapshots) {
append_u8(out, static_cast<std::uint8_t>(snapshot.kind));
append_u32_le(out, snapshot.offset);
append_u8(out, snapshot.width);
append_u8(out, static_cast<std::uint8_t>(snapshot.state));
append_u32_le(out, snapshot.before);
append_u32_le(out, snapshot.intended);
}
const auto checksum = crc32(std::span<const std::uint8_t>(
bytes.data(), bytes.size() - journal_checksum_size));
append_u32_le(out, checksum);
return Result<std::vector<std::uint8_t>>{std::move(bytes)};
}
Result<P104TransactionJournal> parse_transaction_journal(
std::span<const std::uint8_t> bytes) {
const auto envelope = parse_recovery_state(bytes);
if (!envelope.has_value()) {
return Result<P104TransactionJournal>{{envelope.error()}};
}
if (bytes.size() < recovery_header_size + 32 + journal_checksum_size ||
read_u32_le(bytes.data()) != transaction_journal_magic ||
read_u32_le(bytes.data() + sizeof(std::uint32_t)) != transaction_journal_version) {
return Result<P104TransactionJournal>{{invalid_journal(
"Transaction journal header is invalid")}};
}
ByteReader reader(bytes.subspan(
recovery_header_size,
bytes.size() - recovery_header_size - journal_checksum_size));
P104TransactionJournal journal{};
std::uint8_t initial_generation = 0;
std::uint8_t initial_width = 0;
std::uint8_t target_generation = 0;
std::uint8_t accepted_width = 0;
std::uint8_t phase = 0;
std::uint8_t snapshot_count = 0;
if (!reader.read_u64_le(journal.transaction_id) ||
!reader.read_u16_le(journal.gpu_bdf.domain) ||
!reader.read_u8(journal.gpu_bdf.bus) ||
!reader.read_u8(journal.gpu_bdf.device) ||
!reader.read_u8(journal.gpu_bdf.function) ||
!reader.read_u16_le(journal.upstream_bdf.domain) ||
!reader.read_u8(journal.upstream_bdf.bus) ||
!reader.read_u8(journal.upstream_bdf.device) ||
!reader.read_u8(journal.upstream_bdf.function) ||
!reader.read_u16_le(journal.gpu_vendor_id) ||
!reader.read_u16_le(journal.gpu_device_id) ||
!reader.read_u16_le(journal.upstream_vendor_id) ||
!reader.read_u16_le(journal.upstream_device_id) ||
!reader.read_u8(initial_generation) ||
!reader.read_u8(initial_width) ||
!reader.read_u8(target_generation) ||
!reader.read_u8(accepted_width) ||
!reader.read_u8(phase) ||
!reader.read_u8(snapshot_count) ||
snapshot_count > maximum_journal_snapshots) {
return Result<P104TransactionJournal>{{invalid_journal(
"Transaction journal payload is truncated or invalid")}};
}
journal.initial_generation = static_cast<LinkGeneration>(initial_generation);
journal.initial_width = LinkWidth{initial_width};
journal.target_generation = static_cast<LinkGeneration>(target_generation);
journal.accepted_width_ceiling = LinkWidth{accepted_width};
journal.phase = static_cast<P104TransactionPhase>(phase);
journal.snapshots.reserve(snapshot_count);
for (std::uint8_t index = 0; index < snapshot_count; ++index) {
JournalRegisterSnapshot snapshot{};
std::uint8_t kind = 0;
std::uint8_t write_state = 0;
if (!reader.read_u8(kind) ||
!reader.read_u32_le(snapshot.offset) ||
!reader.read_u8(snapshot.width) ||
!reader.read_u8(write_state) ||
!reader.read_u32_le(snapshot.before) ||
!reader.read_u32_le(snapshot.intended)) {
return Result<P104TransactionJournal>{{invalid_journal(
"Transaction journal register list is truncated")}};
}
snapshot.kind = static_cast<JournalRegisterKind>(kind);
snapshot.state = static_cast<JournalWriteState>(write_state);
journal.snapshots.push_back(snapshot);
}
if (!reader.empty()) {
return Result<P104TransactionJournal>{{invalid_journal(
"Transaction journal contains trailing payload data")}};
}
const auto validation = validate_transaction_journal(journal);
if (!validation.has_value()) {
return Result<P104TransactionJournal>{{validation.error()}};
}
if (std::any_of(
journal.snapshots.begin(),
journal.snapshots.end(),
[](const JournalRegisterSnapshot& snapshot) {
return snapshot.state == JournalWriteState::pending;
})) {
if (journal.phase == P104TransactionPhase::committed ||
journal.phase == P104TransactionPhase::recovered) {
return Result<P104TransactionJournal>{{invalid_journal(
"Terminal transaction contains an ambiguous register write")}};
}
journal.phase = P104TransactionPhase::recovery_required;
}
return Result<P104TransactionJournal>{std::move(journal)};
}
Result<P104TransactionPhase> advance_transaction_phase(
P104TransactionPhase current,
P104TransactionPhase next) noexcept {
if (!valid_phase(current) || !valid_phase(next)) {
return Result<P104TransactionPhase>{{invalid_journal(
"Transaction phase value is invalid")}};
}
if (is_next_normal_phase(current, next)) {
return Result<P104TransactionPhase>{next};
}
if (next == P104TransactionPhase::recovery_required &&
current != P104TransactionPhase::committed &&
current != P104TransactionPhase::recovered &&
current != P104TransactionPhase::blocked &&
current != P104TransactionPhase::recovery_required &&
current != P104TransactionPhase::recovering) {
return Result<P104TransactionPhase>{next};
}
if ((current == P104TransactionPhase::recovery_required ||
current == P104TransactionPhase::blocked) &&
next == P104TransactionPhase::recovering) {
return Result<P104TransactionPhase>{next};
}
if (current == P104TransactionPhase::recovering &&
(next == P104TransactionPhase::recovered ||
next == P104TransactionPhase::blocked)) {
return Result<P104TransactionPhase>{next};
}
return Result<P104TransactionPhase>{{invalid_journal(
"Transaction phase transition is not permitted")}};
}
Result<JournalWriteState> advance_journal_write_state(
JournalWriteState current,
JournalWriteState next) noexcept {
if (!valid_write_state(current) || !valid_write_state(next)) {
return Result<JournalWriteState>{{invalid_journal(
"Register write state value is invalid")}};
}
if ((current == JournalWriteState::planned &&
next == JournalWriteState::pending) ||
(current == JournalWriteState::pending &&
(next == JournalWriteState::applied ||
next == JournalWriteState::restored)) ||
(current == JournalWriteState::applied &&
next == JournalWriteState::restored)) {
return Result<JournalWriteState>{next};
}
return Result<JournalWriteState>{{invalid_journal(
"Register write state transition is not permitted")}};
}
Result<void> apply_journaled_write(
P104TransactionJournal& journal,
std::size_t snapshot_index,
const PersistP104TransactionJournal& persist,
const ReadJournaledRegister& read_current,
const ApplyAndVerifyJournaledWrite& apply_and_verify) {
const auto validation = validate_transaction_journal(journal);
if (!validation.has_value()) {
return validation;
}
if (!persist || !read_current || !apply_and_verify ||
snapshot_index >= journal.snapshots.size()) {
return Result<void>{{Error{
ErrorCode::invalid_argument,
"Journaled write requires valid callbacks and a register snapshot"}}};
}
if (journal.phase != P104TransactionPhase::policy_armed &&
journal.phase != P104TransactionPhase::temporary_access &&
journal.phase != P104TransactionPhase::width_configured &&
journal.phase != P104TransactionPhase::link_retrained &&
journal.phase != P104TransactionPhase::gpu_enabled &&
journal.phase != P104TransactionPhase::speed_configured) {
return Result<void>{{invalid_journal(
"Journaled write is not permitted in the current transaction phase")}};
}
auto& snapshot = journal.snapshots[snapshot_index];
if (snapshot.state != JournalWriteState::planned) {
return Result<void>{{invalid_journal(
"Register snapshot is not in the planned state")}};
}
const auto refuse_write = [&journal, &persist](Error error) {
journal.phase = P104TransactionPhase::recovery_required;
const auto recovery_saved = persist(journal);
if (!recovery_saved.has_value()) {
error.message += "; failed to persist recovery-required journal: ";
error.message += recovery_saved.error().message;
}
return Result<void>{{std::move(error)}};
};
const auto current = read_current(snapshot);
if (!current.has_value()) {
return refuse_write(current.error());
}
if (current.get() != snapshot.before) {
return refuse_write(Error{
ErrorCode::invalid_recovery_state,
"Register changed since snapshot; expected " +
std::to_string(snapshot.before) + ", observed " +
std::to_string(current.get())});
}
snapshot.state = JournalWriteState::pending;
const auto pending_saved = persist(journal);
if (!pending_saved.has_value()) {
snapshot.state = JournalWriteState::planned;
return pending_saved;
}
const auto applied = apply_and_verify(snapshot);
if (!applied.has_value()) {
journal.phase = P104TransactionPhase::recovery_required;
const auto recovery_saved = persist(journal);
std::string message = applied.error().message;
if (!recovery_saved.has_value()) {
message += "; failed to persist recovery-required journal: ";
message += recovery_saved.error().message;
}
return Result<void>{{Error{applied.error().code, std::move(message)}}};
}
snapshot.state = JournalWriteState::applied;
const auto applied_saved = persist(journal);
if (applied_saved.has_value()) {
return Result<void>{};
}
journal.phase = P104TransactionPhase::recovery_required;
snapshot.state = JournalWriteState::pending;
const auto recovery_saved = persist(journal);
std::string message = applied_saved.error().message;
if (!recovery_saved.has_value()) {
message += "; failed to persist recovery-required journal: ";
message += recovery_saved.error().message;
}
return Result<void>{{Error{applied_saved.error().code, std::move(message)}}};
}
Result<RecoveryStateStatus> parse_recovery_state(
std::span<const std::uint8_t> bytes) noexcept {
if (bytes.empty()) {
return Result<RecoveryStateStatus>{{RecoveryStateStatus::none}};
}
if (bytes.size() < sizeof(RecoveryRecordHeader)) {
return Result<RecoveryStateStatus>{{Error{
ErrorCode::invalid_recovery_state,
"Recovery record is shorter than its header"}}};
}
RecoveryRecordHeader header{};
std::memcpy(&header, bytes.data(), sizeof(header));
if (header.magic != 0x31534e50u) {
return Result<RecoveryStateStatus>{{Error{
ErrorCode::invalid_recovery_state,
"Recovery record magic mismatch"}}};
}
if (header.version < 1u || header.version > 6u) {
return Result<RecoveryStateStatus>{{Error{
ErrorCode::invalid_recovery_state,
"Unsupported recovery schema"}}};
}
if (header.payload_size != bytes.size()) {
return Result<RecoveryStateStatus>{{Error{
ErrorCode::invalid_recovery_state,
"Recovery payload size mismatch"}}};
}
if (header.version == 6u) {
constexpr auto checksum_size = sizeof(std::uint32_t);
if (bytes.size() < sizeof(RecoveryRecordHeader) + checksum_size) {
return Result<RecoveryStateStatus>{{Error{
ErrorCode::invalid_recovery_state,
"Version 6 recovery record is missing its checksum"}}};
}
const auto checksum_offset = bytes.size() - checksum_size;
const auto expected_checksum = read_u32_le(bytes.data() + checksum_offset);
if (crc32(bytes.first(checksum_offset)) != expected_checksum) {
return Result<RecoveryStateStatus>{{Error{
ErrorCode::invalid_recovery_state,
"Version 6 recovery checksum mismatch"}}};
}
}
return Result<RecoveryStateStatus>{{RecoveryStateStatus::pending}};
}
}
#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <Windows.h>
#include <bcrypt.h>
#include <SetupAPI.h>
#include <cfgmgr32.h>
#include <winsvc.h>
#include <conio.h>
namespace pseries::platform {
struct CudaBandwidth {
std::size_t bytes{};
double device_to_host_mib_s{};
double host_to_device_mib_s{};
double device_to_device_mib_s{};
};
[[nodiscard]] Result<CudaBandwidth> measure_cuda_bandwidth();
}
namespace pseries::platform {
class SeavoBackend final {
public:
[[nodiscard]] static Result<std::unique_ptr<SeavoBackend>> load(
const std::wstring& driver_path);
SeavoBackend(const SeavoBackend&) = delete;
SeavoBackend& operator=(const SeavoBackend&) = delete;
~SeavoBackend();
[[nodiscard]] Result<void> close();
[[nodiscard]] Result<std::uint32_t> read_physical(
std::uint64_t address,
std::uint32_t width) const;
[[nodiscard]] Result<void> write_physical(
std::uint64_t address,
std::uint32_t width,
std::uint32_t value) const;
private:
SeavoBackend(HANDLE device, SC_HANDLE manager, SC_HANDLE service) noexcept;
HANDLE device_{INVALID_HANDLE_VALUE};
SC_HANDLE manager_{};
SC_HANDLE service_{};
};
}
namespace pseries::platform {
struct PciLinkInspection {
std::uint16_t vendor_id{};
std::uint16_t device_id{};
PcieLinkInformation link;
};
struct PciUpstreamBridge {
PciBdf bdf;
std::uint16_t vendor_id{};
std::uint16_t device_id{};
};
[[nodiscard]] Result<PciLinkInspection> inspect_pcie_link(
const SeavoBackend& backend,
std::span<const McfgAllocation> allocations,
const PciBdf& bdf);
[[nodiscard]] Result<PciUpstreamBridge> find_upstream_pcie_bridge(
const SeavoBackend& backend,
std::span<const McfgAllocation> allocations,
const PciBdf& gpu_bdf);
struct PciDeviceRecord {
HardwareIdentity identity;
PciBusAddress bus_address;
std::wstring instance_id;
std::wstring description;
std::wstring location;
std::wstring driver_registry_key;
std::wstring driver_version;
std::wstring driver_provider;
std::wstring driver_inf_path;
};
[[nodiscard]] Result<std::vector<PciDeviceRecord>> enumerate_present_pci_devices();
[[nodiscard]] Result<void> set_pci_device_enabled(
const std::wstring& instance_id,
bool enable,
bool wait_for_completion = true);
[[nodiscard]] Result<std::vector<McfgAllocation>> read_system_mcfg();
[[nodiscard]] Result<PciBdf> resolve_p104_gpu_bdf();
struct TargetTopology {
PciDeviceRecord gpu;
PciBdf gpu_bdf;
PciBdf upstream_bdf;
std::uint16_t gpu_vendor_id{};
std::uint16_t gpu_device_id{};
std::uint16_t upstream_vendor_id{};
std::uint16_t upstream_device_id{};
std::vector<McfgAllocation> allocations;
};
[[nodiscard]] Result<TargetTopology> resolve_p104_target_topology(
const std::wstring& driver_path);
}
namespace pseries::platform::detail {
using AtomicFileWriter = std::function<Result<void>(
const std::wstring&, std::string_view)>;
using AtomicFileReplacer = std::function<Result<void>(
const std::wstring&, const std::wstring&)>;
using AtomicFileRemover = std::function<Result<void>(const std::wstring&)>;
[[nodiscard]] Result<void> atomic_replace_file(
const std::wstring& destination,
const std::wstring& temporary,
std::string_view contents,
const AtomicFileWriter& write,
const AtomicFileReplacer& replace,
const AtomicFileRemover& remove);
}
namespace pseries::platform::detail {
[[nodiscard]] bool gen2_readiness_confirmed(
LinkGeneration target_generation,
const PcieLinkInformation& gpu_link,
const PcieLinkInformation& upstream_link) noexcept;
[[nodiscard]] bool gen2_readiness_after_status(
bool previously_ready,
LinkGeneration target_generation,
const PcieLinkInformation& gpu_link,
const PcieLinkInformation& upstream_link) noexcept;
class Gen2StabilityWindow final {
public:
explicit Gen2StabilityWindow(
std::uint64_t minimum_stable_ms) noexcept;
[[nodiscard]] bool observe(
bool stable_sample,
std::uint64_t now_ms) noexcept;
private:
std::uint64_t minimum_stable_ms_;
std::optional<std::uint64_t> stable_since_ms_;
std::optional<std::uint64_t> last_sample_ms_;
};
[[nodiscard]] bool should_attempt_gen2_recovery(
bool pause_requested) noexcept;
[[nodiscard]] bool method2_width_already_satisfied(
const PcieLinkInformation& gpu_link,
const PcieLinkInformation& upstream_link,
std::uint8_t target_lanes) noexcept;
[[nodiscard]] bool method2_width_target_supported(
const PcieLinkInformation& gpu_link,
const PcieLinkInformation& upstream_link,
std::uint8_t target_lanes) noexcept;
[[nodiscard]] bool width_declaration_required(
const PcieLinkInformation& gpu_link,
const PcieLinkInformation& upstream_link,
std::uint8_t target_lanes) noexcept;
[[nodiscard]] std::string gen2_method1_fallback_diagnostic(
std::string_view error_message);
void clear_gen2_worker_status_on_failure(
std::atomic_bool& fallback_active,
std::atomic_bool& readiness_confirmed) noexcept;
[[nodiscard]] std::string gen2_readiness_response(
bool configured,
bool ready,
std::string_view last_error = {});
[[nodiscard]] bool gen2_readiness_is_confirmed(
std::string_view response) noexcept;
[[nodiscard]] std::string gen2_fallback_error(
std::string_view method1_error,
std::string_view method2_stage,
std::string_view method2_error);
[[nodiscard]] bool should_retry_gen2_readiness(
std::string_view response) noexcept;
[[nodiscard]] bool should_attempt_gen2_method1(
bool method1_already_attempted) noexcept;
[[nodiscard]] constexpr bool should_clear_gen2_profile_key_on_pause(
bool gen2_ready,
bool method2_fallback_active) noexcept {
return !gen2_ready || method2_fallback_active;
}
[[nodiscard]] bool method2_worker_startup_timed_out(
std::uint64_t started_ms,
std::uint64_t now_ms,
std::uint64_t timeout_ms) noexcept;
}
namespace pseries::platform::detail {
[[nodiscard]] std::uint32_t next_ipc_retry_delay(
std::uint32_t previous_delay_ms) noexcept;
}
namespace pseries::platform::detail {
[[nodiscard]] bool should_retry_service_pipe_open(
std::uint32_t error_code,
std::uint64_t now_ms,
std::uint64_t deadline_ms,
bool service_active) noexcept;
}
namespace pseries::platform {
inline constexpr wchar_t kDefaultDriverPath[] =
L"C:\\ProgramData\\P2UNLOCK\\drivers\\SvIoCtrlx64.sys";
[[nodiscard]] std::wstring p104_profile_path();
[[nodiscard]] Result<P104ServiceProfile> load_p104_service_profile();
[[nodiscard]] Result<void> save_p104_service_profile(
const P104ServiceProfile& profile);
[[nodiscard]] Result<void> clear_p104_service_profile();
[[nodiscard]] std::wstring default_driver_path();
[[nodiscard]] Result<void> save_transaction_journal(
const std::wstring& path,
const P104TransactionJournal& journal);
[[nodiscard]] Result<P104TransactionJournal> load_transaction_journal(
const std::wstring& path);
[[nodiscard]] Result<void> clear_transaction_journal(const std::wstring& path);
}
namespace pseries::platform::detail {
[[nodiscard]] Error declaration_rollback_error(
Error primary,
std::uint32_t previous_value,
const std::function<Result<void>()>& restore,
const std::function<Result<std::uint32_t>()>& readback);
}
namespace pseries::platform {
struct P104UnlockRequest {
std::wstring driver_path;
std::wstring journal_path;
std::wstring gpu_instance_id;
PciBdf gpu_bdf;
PciBdf upstream_bdf;
std::uint16_t gpu_vendor_id{nvidia_vendor_id};
std::uint16_t gpu_device_id{p104_100_device_id};
std::uint16_t upstream_vendor_id{0x8086};
std::uint16_t upstream_device_id{0x0151};
std::vector<McfgAllocation> allocations;
std::uint8_t target_lanes{0};
std::uint8_t gpu_link_control_2_width{2};
LinkGeneration target_generation{LinkGeneration::gen2};
bool skip_pnp_disable{false};
bool width_only{false};
bool allow_blocked_journal_rebase{false};
std::function<void(const char*)> progress;
};
struct P104PlanPreview {
PciLinkInspection gpu_link;
PciLinkInspection upstream_link;
std::uint64_t bar0_base{};
P104InitialRegisters initial;
P104TargetProfile target;
std::uint8_t accepted_lanes{};
LinkGeneration target_generation{LinkGeneration::gen2};
bool width_change_needed{false};
std::vector<JournalRegisterSnapshot> policy_and_width;
bool already_target{false};
bool target_reached{false};
};
[[nodiscard]] Result<P104PlanPreview> inspect_p104_plan(
const P104UnlockRequest& request);
[[nodiscard]] Result<P104TransactionJournal> execute_p104_unlock(
const P104UnlockRequest& request);
[[nodiscard]] Result<void> reconcile_p104_journal(
const P104UnlockRequest& request);
struct P104DeclarationRequest {
std::wstring driver_path;
PciBdf gpu_bdf;
PciBdf upstream_bdf;
std::uint16_t gpu_vendor_id{nvidia_vendor_id};
std::uint16_t gpu_device_id{p104_100_device_id};
std::uint16_t upstream_vendor_id{};
std::uint16_t upstream_device_id{};
std::vector<McfgAllocation> allocations;
std::function<void(const char*)> progress;
};
struct P104DeclarationStatus {
PciLinkInspection gpu_link;
PciLinkInspection upstream_link;
std::uint64_t bar0_base{};
std::uint32_t link_config{};
std::uint8_t declared_width{};
std::uint8_t negotiated_width{};
bool stable_link{false};
};
[[nodiscard]] Result<P104DeclarationStatus> inspect_p104_declaration(
const P104DeclarationRequest& request);
[[nodiscard]] Result<P104DeclarationStatus> execute_p104_declaration(
const P104DeclarationRequest& request,
std::uint8_t lanes);
[[nodiscard]] Result<P104DeclarationStatus> execute_p104_decorative_x16(
const P104DeclarationRequest& request);
[[nodiscard]] Result<P104DeclarationStatus> execute_p104_declaration_negotiated(
const P104DeclarationRequest& request);
struct P104HoldRequest {
std::wstring driver_path;
PciBdf gpu_bdf;
PciBdf upstream_bdf;
std::vector<McfgAllocation> allocations;
std::uint32_t duration_ms{0};
bool method1_passed{false};
bool resume_monitor_only{false};
std::function<bool()> stop_requested;
std::function<void(const char*)> progress;
std::function<Result<void>(
const detail::Gen2MonitorSample&, const char*)> monitor_status;
};
[[nodiscard]] Result<void> hold_p104_gen2(const P104HoldRequest& request);
[[nodiscard]] Result<bool> p104_gen2_stable(const P104HoldRequest& request,
std::uint32_t duration_ms,
std::uint32_t interval_ms);
}
namespace pseries::platform {
inline constexpr wchar_t kP2UnlockServiceName[] = L"P2UNLOCK";
[[nodiscard]] std::wstring installed_p2unlock_directory();
[[nodiscard]] std::wstring installed_p2unlock_executable();
[[nodiscard]] Result<void> install_p2unlock_program_files(
const std::wstring& source_exe);
[[nodiscard]] Result<void> uninstall_p2unlock_program_files();
[[nodiscard]] Result<void> install_p2unlock_service(
const std::wstring& exe_path,
const std::wstring& driver_path);
[[nodiscard]] Result<void> uninstall_p2unlock_service();
[[nodiscard]] Result<void> start_p2unlock_service();
[[nodiscard]] Result<void> stop_p2unlock_service();
[[nodiscard]] Result<bool> p2unlock_service_is_active();
[[nodiscard]] Result<void> send_service_command(
std::string_view command,
std::string& response);
[[nodiscard]] Result<void> serve_service_commands(
    HANDLE stop_event,
    const std::function<std::string(std::string)>& handler);
[[nodiscard]] Result<void> apply_p104_service_profile(
const P104ServiceProfile& profile);
[[nodiscard]] Result<P104Profile> detect_current_p104_profile();
[[nodiscard]] Result<void> apply_p104_width(std::uint8_t lanes);
[[nodiscard]] Result<void> prepare_p104_width_for_method2(
std::uint8_t lanes);
[[nodiscard]] Result<void> apply_p104_gen2_method1();
[[nodiscard]] Result<void> run_p2unlock_service();
}
#include "cli/format.hpp"
#ifndef LOAD_LIBRARY_SEARCH_SYSTEM32
#define LOAD_LIBRARY_SEARCH_SYSTEM32 0x00000800
#endif
namespace pseries::platform {
namespace {
using CUresult = int;
using CUdevice = int;
using CUcontext = void*;
using CUdeviceptr = unsigned long long;
using CuInitFn = CUresult (*)(unsigned int);
using CuDeviceGetByPCIBusIdFn = CUresult (*)(CUdevice*, const char*);
using CuCtxCreateFn = CUresult (*)(CUcontext*, unsigned int, CUdevice);
using CuCtxDestroyFn = CUresult (*)(CUcontext);
using CuCtxSynchronizeFn = CUresult (*)();
using CuMemAllocFn = CUresult (*)(CUdeviceptr*, std::size_t);
using CuMemFreeFn = CUresult (*)(CUdeviceptr);
using CuMemHostAllocFn = CUresult (*)(void**, std::size_t, unsigned int);
using CuMemFreeHostFn = CUresult (*)(void*);
using CuMemcpyHtoDFn = CUresult (*)(CUdeviceptr, const void*, std::size_t);
using CuMemcpyDtoHFn = CUresult (*)(void*, CUdeviceptr, std::size_t);
using CuMemcpyDtoDFn = CUresult (*)(CUdeviceptr, CUdeviceptr, std::size_t);
using CuGetErrorStringFn = CUresult (*)(CUresult, const char**);
constexpr unsigned int kCuMemHostAllocPortable = 0x01u;
constexpr CUresult kCuErrorUnknown = 999;
constexpr unsigned int kCudaDeviceInitAttempts = 10;
constexpr DWORD kCudaDeviceInitRetryMs = 500;
constexpr unsigned int kCudaTransferRetryAttempts = 3;
constexpr DWORD kCudaTransferRetryMs = 500;
Error cuda_error(
CuGetErrorStringFn get_error_string,
CUresult result,
const std::string& operation) {
const char* description = nullptr;
if (get_error_string != nullptr && get_error_string(result, &description) == 0 &&
description != nullptr) {
return Error{
ErrorCode::service_error,
operation + " failed: " + description +
" (CUresult " + std::to_string(result) + ")"};
}
return Error{
ErrorCode::service_error,
operation + " failed with CUresult " + std::to_string(result)};
}
double bandwidth_mib_s(std::size_t bytes, double seconds) {
if (seconds <= 0.0) {
return 0.0;
}
return static_cast<double>(bytes) / seconds / (1024.0 * 1024.0);
}
std::string cuda_pci_bus_id(const PciBdf& bdf) {
std::ostringstream output;
output << std::hex << std::setfill('0')
<< std::setw(4) << bdf.domain << ':'
<< std::setw(2) << static_cast<unsigned>(bdf.bus) << ':'
<< std::setw(2) << static_cast<unsigned>(bdf.device) << '.'
<< static_cast<unsigned>(bdf.function);
return output.str();
}
}
Result<CudaBandwidth> run_cuda_transfer(
std::size_t buffer_bytes,
int iterations) {
const auto library = LoadLibraryExW(
L"nvcuda.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
if (library == nullptr) {
return Result<CudaBandwidth>{{Error{
ErrorCode::hardware_not_found,
"NVIDIA CUDA driver not found: nvcuda.dll is missing from System32"}}};
}
const auto cuInit = reinterpret_cast<CuInitFn>(GetProcAddress(library, "cuInit"));
const auto cuDeviceGetByPCIBusId = reinterpret_cast<CuDeviceGetByPCIBusIdFn>(
GetProcAddress(library, "cuDeviceGetByPCIBusId"));
const auto cuCtxCreate = reinterpret_cast<CuCtxCreateFn>(GetProcAddress(library, "cuCtxCreate"));
const auto cuCtxDestroy = reinterpret_cast<CuCtxDestroyFn>(GetProcAddress(library, "cuCtxDestroy"));
const auto cuCtxSynchronize = reinterpret_cast<CuCtxSynchronizeFn>(
GetProcAddress(library, "cuCtxSynchronize"));
const auto cuMemAlloc = reinterpret_cast<CuMemAllocFn>(GetProcAddress(library, "cuMemAlloc"));
const auto cuMemFree = reinterpret_cast<CuMemFreeFn>(GetProcAddress(library, "cuMemFree"));
const auto cuMemHostAlloc = reinterpret_cast<CuMemHostAllocFn>(
GetProcAddress(library, "cuMemHostAlloc"));
const auto cuMemFreeHost = reinterpret_cast<CuMemFreeHostFn>(
GetProcAddress(library, "cuMemFreeHost"));
const auto cuMemcpyHtoD = reinterpret_cast<CuMemcpyHtoDFn>(GetProcAddress(library, "cuMemcpyHtoD"));
const auto cuMemcpyDtoH = reinterpret_cast<CuMemcpyDtoHFn>(GetProcAddress(library, "cuMemcpyDtoH"));
const auto cuMemcpyDtoD = reinterpret_cast<CuMemcpyDtoDFn>(GetProcAddress(library, "cuMemcpyDtoD"));
const auto cuGetErrorString = reinterpret_cast<CuGetErrorStringFn>(
GetProcAddress(library, "cuGetErrorString"));
if (cuInit == nullptr || cuDeviceGetByPCIBusId == nullptr || cuCtxCreate == nullptr ||
cuCtxDestroy == nullptr || cuCtxSynchronize == nullptr ||
cuMemAlloc == nullptr || cuMemFree == nullptr ||
cuMemHostAlloc == nullptr || cuMemFreeHost == nullptr ||
cuMemcpyHtoD == nullptr || cuMemcpyDtoH == nullptr ||
cuMemcpyDtoD == nullptr) {
static_cast<void>(FreeLibrary(library));
return Result<CudaBandwidth>{{Error{
ErrorCode::not_implemented,
"The NVIDIA driver is missing required CUDA API functions"}}};
}
CUcontext context = nullptr;
CUdeviceptr device_buffer = 0;
CUdeviceptr device_buffer_peer = 0;
unsigned char* original = nullptr;
unsigned char* readback = nullptr;
bool context_created = false;
bool buffer_allocated = false;
bool peer_buffer_allocated = false;
bool original_allocated = false;
bool readback_allocated = false;
bool cleanup_complete = false;
const auto cleanup_resources = [&](void*) noexcept {
if (cleanup_complete) {
return;
}
if (peer_buffer_allocated) {
static_cast<void>(cuMemFree(device_buffer_peer));
}
if (buffer_allocated) {
static_cast<void>(cuMemFree(device_buffer));
}
if (original_allocated) {
static_cast<void>(cuMemFreeHost(original));
}
if (readback_allocated) {
static_cast<void>(cuMemFreeHost(readback));
}
if (context_created) {
static_cast<void>(cuCtxDestroy(context));
}
static_cast<void>(FreeLibrary(library));
cleanup_complete = true;
};
std::unique_ptr<void, decltype(cleanup_resources)> cleanup_guard(
static_cast<void*>(&context), cleanup_resources);
const auto finish = [&](Result<CudaBandwidth> result) {
cleanup_resources(nullptr);
return result;
};
CUdevice device = 0;
CUresult result = kCuErrorUnknown;
for (unsigned int attempt = 0;
attempt < kCudaDeviceInitAttempts;
++attempt) {
result = cuInit(0);
if (result != 0) {
if (result != kCuErrorUnknown ||
attempt + 1 == kCudaDeviceInitAttempts) {
return finish(Result<CudaBandwidth>{{
cuda_error(cuGetErrorString, result, "cuInit")}});
}
Sleep(kCudaDeviceInitRetryMs);
continue;
}
const auto gpu_bdf = resolve_p104_gpu_bdf();
if (!gpu_bdf.has_value()) {
return finish(Result<CudaBandwidth>{{Error{
ErrorCode::hardware_not_found,
"Could not find the CUDA target: " + gpu_bdf.error().message}}});
}
const auto bus_id = cuda_pci_bus_id(gpu_bdf.get());
result = cuDeviceGetByPCIBusId(&device, bus_id.c_str());
if (result != 0) {
if (result != kCuErrorUnknown ||
attempt + 1 == kCudaDeviceInitAttempts) {
return finish(Result<CudaBandwidth>{{
cuda_error(
cuGetErrorString, result, "cuDeviceGetByPCIBusId " + bus_id)}});
}
Sleep(kCudaDeviceInitRetryMs);
continue;
}
context = nullptr;
result = cuCtxCreate(&context, 0, device);
if (result == 0) {
break;
}
if (result != kCuErrorUnknown ||
attempt + 1 == kCudaDeviceInitAttempts) {
return finish(Result<CudaBandwidth>{{
cuda_error(cuGetErrorString, result, "cuCtxCreate")}});
}
if (context != nullptr) {
static_cast<void>(cuCtxDestroy(context));
context = nullptr;
}
Sleep(kCudaDeviceInitRetryMs);
}
if (result != 0) {
return finish(Result<CudaBandwidth>{{
cuda_error(cuGetErrorString, result, "CUDA device initialization")}});
}
context_created = true;
result = cuMemAlloc(&device_buffer, buffer_bytes);
if (result != 0) {
return finish(Result<CudaBandwidth>{{
cuda_error(cuGetErrorString, result, "cuMemAlloc")}});
}
buffer_allocated = true;
result = cuMemAlloc(&device_buffer_peer, buffer_bytes);
if (result != 0) {
return finish(Result<CudaBandwidth>{{
cuda_error(cuGetErrorString, result, "cuMemAlloc peer")}});
}
peer_buffer_allocated = true;
result = cuMemHostAlloc(
reinterpret_cast<void**>(&original), buffer_bytes,
kCuMemHostAllocPortable);
if (result != 0) {
return finish(Result<CudaBandwidth>{{
cuda_error(cuGetErrorString, result, "cuMemHostAlloc original")}});
}
original_allocated = true;
result = cuMemHostAlloc(
reinterpret_cast<void**>(&readback), buffer_bytes,
kCuMemHostAllocPortable);
if (result != 0) {
return finish(Result<CudaBandwidth>{{
cuda_error(cuGetErrorString, result, "cuMemHostAlloc readback")}});
}
readback_allocated = true;
for (std::size_t index = 0; index < buffer_bytes; ++index) {
original[index] = static_cast<unsigned char>((index * 31u + 7u) & 0xFFu);
}
enum class CopyDirection {
host_to_device,
device_to_host,
device_to_device,
peer_to_host
};
auto copy_and_time = [&](CopyDirection direction) -> Result<double> {
const auto start = std::chrono::steady_clock::now();
const char* operation = "CUDA copy";
CUresult copy_result = 0;
switch (direction) {
case CopyDirection::host_to_device:
operation = "cuMemcpyHtoD";
copy_result = cuMemcpyHtoD(device_buffer, original, buffer_bytes);
break;
case CopyDirection::device_to_host:
operation = "cuMemcpyDtoH";
copy_result = cuMemcpyDtoH(readback, device_buffer, buffer_bytes);
break;
case CopyDirection::device_to_device:
operation = "cuMemcpyDtoD";
copy_result = cuMemcpyDtoD(device_buffer_peer, device_buffer, buffer_bytes);
break;
case CopyDirection::peer_to_host:
operation = "cuMemcpyDtoH peer";
copy_result = cuMemcpyDtoH(readback, device_buffer_peer, buffer_bytes);
break;
}
if (copy_result != 0) {
return Result<double>{{cuda_error(cuGetErrorString, copy_result, operation)}};
}
const CUresult sync_result = cuCtxSynchronize();
if (sync_result != 0) {
return Result<double>{{cuda_error(
cuGetErrorString, sync_result, "cuCtxSynchronize")}};
}
const auto end = std::chrono::steady_clock::now();
return Result<double>{std::chrono::duration<double>(end - start).count()};
};
const auto warmup = copy_and_time(CopyDirection::host_to_device);
if (!warmup.has_value()) {
return finish(Result<CudaBandwidth>{{warmup.error()}});
}
const auto warmup_peer = copy_and_time(CopyDirection::device_to_device);
if (!warmup_peer.has_value()) {
return finish(Result<CudaBandwidth>{{warmup_peer.error()}});
}
double best_host_to_device = 0.0;
double best_device_to_host = 0.0;
double best_device_to_device = 0.0;
for (int iteration = 0; iteration < iterations; ++iteration) {
const auto host_to_device = copy_and_time(CopyDirection::host_to_device);
if (!host_to_device.has_value()) {
return finish(Result<CudaBandwidth>{{host_to_device.error()}});
}
if (best_host_to_device == 0.0 ||
host_to_device.get() < best_host_to_device) {
best_host_to_device = host_to_device.get();
}
const auto device_to_host = copy_and_time(CopyDirection::device_to_host);
if (!device_to_host.has_value()) {
return finish(Result<CudaBandwidth>{{device_to_host.error()}});
}
if (best_device_to_host == 0.0 ||
device_to_host.get() < best_device_to_host) {
best_device_to_host = device_to_host.get();
}
if (std::memcmp(original, readback, buffer_bytes) != 0) {
return finish(Result<CudaBandwidth>{{Error{
ErrorCode::service_error,
"CUDA full-buffer copy validation failed"}}});
}
const auto device_to_device = copy_and_time(CopyDirection::device_to_device);
if (!device_to_device.has_value()) {
return finish(Result<CudaBandwidth>{{device_to_device.error()}});
}
if (best_device_to_device == 0.0 ||
device_to_device.get() < best_device_to_device) {
best_device_to_device = device_to_device.get();
}
}
const auto peer_readback = copy_and_time(CopyDirection::peer_to_host);
if (!peer_readback.has_value()) {
return finish(Result<CudaBandwidth>{{peer_readback.error()}});
}
if (std::memcmp(original, readback, buffer_bytes) != 0) {
return finish(Result<CudaBandwidth>{{Error{
ErrorCode::service_error,
"CUDA device-to-device copy validation failed"}}});
}
for (std::size_t index = 0; index < buffer_bytes; ++index) {
original[index] = static_cast<unsigned char>(~original[index]);
}
const auto inverse_write = copy_and_time(CopyDirection::host_to_device);
if (!inverse_write.has_value()) {
return finish(Result<CudaBandwidth>{{inverse_write.error()}});
}
const auto inverse_read = copy_and_time(CopyDirection::device_to_host);
if (!inverse_read.has_value()) {
return finish(Result<CudaBandwidth>{{inverse_read.error()}});
}
if (std::memcmp(original, readback, buffer_bytes) != 0) {
return finish(Result<CudaBandwidth>{{Error{
ErrorCode::service_error,
"CUDA inverse-buffer copy validation failed"}}});
}
CudaBandwidth bandwidth{};
bandwidth.bytes = buffer_bytes;
bandwidth.device_to_host_mib_s = bandwidth_mib_s(buffer_bytes, best_device_to_host);
bandwidth.host_to_device_mib_s = bandwidth_mib_s(buffer_bytes, best_host_to_device);
bandwidth.device_to_device_mib_s = bandwidth_mib_s(buffer_bytes, best_device_to_device);
return finish(Result<CudaBandwidth>{bandwidth});
}
Result<CudaBandwidth> measure_cuda_bandwidth() {
for (unsigned int attempt = 0;
attempt < kCudaTransferRetryAttempts;
++attempt) {
const auto result = run_cuda_transfer(64u * 1024u * 1024u, 3);
if (result.has_value() ||
result.error().message.find("(CUresult 999)") == std::string::npos ||
attempt + 1 == kCudaTransferRetryAttempts) {
return result;
}
Sleep(kCudaTransferRetryMs);
}
return Result<CudaBandwidth>{{Error{
ErrorCode::service_error,
"CUDA bandwidth test retries were exhausted"}}};
}
}
namespace pseries::platform::detail {
namespace {
void append_cleanup_failure(std::string& message, const Error& cleanup) {
message += "; temporary-file cleanup failed: ";
message += cleanup.message;
}
}
Result<void> atomic_replace_file(
const std::wstring& destination,
const std::wstring& temporary,
std::string_view contents,
const AtomicFileWriter& write,
const AtomicFileReplacer& replace,
const AtomicFileRemover& remove) {
if (destination.empty() || temporary.empty() || temporary == destination) {
return Result<void>{{Error{
ErrorCode::invalid_argument,
"Atomic file replacement requires distinct non-empty paths"}}};
}
const auto written = write(temporary, contents);
if (!written.has_value()) {
auto error = written.error();
const auto removed = remove(temporary);
if (!removed.has_value()) {
append_cleanup_failure(error.message, removed.error());
}
return Result<void>{{std::move(error)}};
}
const auto replaced = replace(temporary, destination);
if (!replaced.has_value()) {
auto error = replaced.error();
const auto removed = remove(temporary);
if (!removed.has_value()) {
append_cleanup_failure(error.message, removed.error());
}
return Result<void>{{std::move(error)}};
}
return Result<void>{};
}
}
namespace pseries::platform::detail {
namespace {
constexpr std::uint64_t kMaximumGen2SampleGapMs = 1000;
}
bool gen2_readiness_confirmed(
LinkGeneration target_generation,
const PcieLinkInformation& gpu_link,
const PcieLinkInformation& upstream_link) noexcept {
return target_generation == LinkGeneration::gen2 &&
gpu_link.current_generation == LinkGeneration::gen2 &&
upstream_link.current_generation == LinkGeneration::gen2 &&
gpu_link.training_state == LinkTrainingState::stable &&
upstream_link.training_state == LinkTrainingState::stable &&
gpu_link.negotiated_width.lanes != 0 &&
gpu_link.negotiated_width.lanes ==
upstream_link.negotiated_width.lanes;
}
bool gen2_readiness_after_status(
bool previously_ready,
LinkGeneration target_generation,
const PcieLinkInformation& gpu_link,
const PcieLinkInformation& upstream_link) noexcept {
return previously_ready &&
gen2_readiness_confirmed(
target_generation, gpu_link, upstream_link);
}
Gen2StabilityWindow::Gen2StabilityWindow(
std::uint64_t minimum_stable_ms) noexcept
: minimum_stable_ms_(minimum_stable_ms) {
}
bool Gen2StabilityWindow::observe(
bool stable_sample,
std::uint64_t now_ms) noexcept {
if (!stable_sample) {
stable_since_ms_.reset();
last_sample_ms_.reset();
return false;
}
if (!stable_since_ms_.has_value() ||
!last_sample_ms_.has_value() ||
now_ms < *last_sample_ms_ ||
now_ms - *last_sample_ms_ > kMaximumGen2SampleGapMs) {
stable_since_ms_ = now_ms;
last_sample_ms_ = now_ms;
return minimum_stable_ms_ == 0;
}
last_sample_ms_ = now_ms;
return now_ms - *stable_since_ms_ >= minimum_stable_ms_;
}
bool should_attempt_gen2_recovery(bool pause_requested) noexcept {
return !pause_requested;
}
bool method2_width_already_satisfied(
const PcieLinkInformation& gpu_link,
const PcieLinkInformation& upstream_link,
std::uint8_t target_lanes) noexcept {
const auto valid_target = target_lanes == 4 ||
target_lanes == 8 || target_lanes == 16;
const auto supported_generation =
gpu_link.current_generation == LinkGeneration::gen1 ||
gpu_link.current_generation == LinkGeneration::gen2;
return valid_target &&
supported_generation &&
upstream_link.current_generation == gpu_link.current_generation &&
gpu_link.training_state == LinkTrainingState::stable &&
upstream_link.training_state == LinkTrainingState::stable &&
gpu_link.negotiated_width.lanes == target_lanes &&
upstream_link.negotiated_width.lanes == target_lanes;
}
bool method2_width_target_supported(
const PcieLinkInformation& gpu_link,
const PcieLinkInformation& upstream_link,
std::uint8_t target_lanes) noexcept {
const bool valid_target =
target_lanes == 4 || target_lanes == 8 || target_lanes == 16;
const bool stable_links =
gpu_link.training_state == LinkTrainingState::stable &&
upstream_link.training_state == LinkTrainingState::stable;
return valid_target &&
stable_links &&
upstream_link.maximum_width.has_value() &&
upstream_link.maximum_width->lanes >= target_lanes;
}
bool width_declaration_required(
const PcieLinkInformation& gpu_link,
const PcieLinkInformation& upstream_link,
std::uint8_t target_lanes) noexcept {
const bool valid_target =
target_lanes == 4 || target_lanes == 8 || target_lanes == 16;
const bool supported_generation =
gpu_link.current_generation == LinkGeneration::gen1 ||
gpu_link.current_generation == LinkGeneration::gen2;
const bool upstream_supports_target =
upstream_link.maximum_width.has_value() &&
upstream_link.maximum_width->lanes >= target_lanes;
const bool gpu_already_declares_target =
gpu_link.maximum_width.has_value() &&
gpu_link.maximum_width->lanes >= target_lanes;
return valid_target &&
supported_generation &&
gpu_link.training_state == LinkTrainingState::stable &&
upstream_link.training_state == LinkTrainingState::stable &&
upstream_supports_target &&
!gpu_already_declares_target;
}
std::string gen2_method1_fallback_diagnostic(
std::string_view error_message) {
std::string diagnostic =
"P2UNLOCK: Method 1 path returned an error: ";
diagnostic.append(error_message);
diagnostic += ". Switching to Method 2.\n";
return diagnostic;
}
void clear_gen2_worker_status_on_failure(
std::atomic_bool& fallback_active,
std::atomic_bool& readiness_confirmed) noexcept {
readiness_confirmed.store(false);
fallback_active.store(false);
}
std::string gen2_readiness_response(
bool configured,
bool ready,
std::string_view last_error) {
if (!configured) {
return "OK gen2=not-configured";
}
if (ready) {
return "OK gen2=ready";
}
if (!last_error.empty()) {
return "ERR gen2-apply-failed: " + std::string(last_error);
}
return "ERR gen2-not-ready";
}
bool gen2_readiness_is_confirmed(
std::string_view response) noexcept {
return response == "OK gen2=ready" ||
response.rfind("OK gen2=ready profile=", 0) == 0;
}
std::string gen2_fallback_error(
std::string_view method1_error,
std::string_view method2_stage,
std::string_view method2_error) {
std::string result;
if (!method1_error.empty()) {
result = "Method 1 failed: ";
result.append(method1_error);
result += "; ";
}
result += "Method 2 ";
result.append(method2_stage);
result += " failed: ";
result.append(method2_error);
return result;
}
bool should_retry_gen2_readiness(
std::string_view response) noexcept {
return response == "ERR gen2-not-ready" ||
response.starts_with("ERR gen2-apply-failed:");
}
bool should_attempt_gen2_method1(
bool method1_already_attempted) noexcept {
return !method1_already_attempted;
}
bool method2_worker_startup_timed_out(
std::uint64_t started_ms,
std::uint64_t now_ms,
std::uint64_t timeout_ms) noexcept {
return now_ms >= started_ms && now_ms - started_ms >= timeout_ms;
}
}
namespace pseries::platform::detail {
std::uint32_t next_ipc_retry_delay(
std::uint32_t previous_delay_ms) noexcept {
if (previous_delay_ms == 0) {
return 1000;
}
if (previous_delay_ms >= 15000) {
return 30000;
}
return previous_delay_ms * 2;
}
}
namespace pseries::platform::detail {
bool should_retry_service_pipe_open(
std::uint32_t error_code,
std::uint64_t now_ms,
std::uint64_t deadline_ms,
bool service_active) noexcept {
return now_ms < deadline_ms &&
(error_code == ERROR_PIPE_BUSY ||
(service_active && error_code == ERROR_FILE_NOT_FOUND));
}
}
namespace pseries::platform {
namespace {
namespace seavo {
inline constexpr std::uint32_t physical_read_ioctl = 0x9C406104;
inline constexpr std::uint32_t physical_write_ioctl = 0x9C40A108;
inline constexpr std::size_t physical_access_header_size = 16;
struct PhysicalAccessHeader {
std::uint64_t address{};
std::uint32_t element_size{};
std::uint32_t count{};
};
static_assert(sizeof(PhysicalAccessHeader) == physical_access_header_size);
static_assert(offsetof(PhysicalAccessHeader, address) == 0);
static_assert(offsetof(PhysicalAccessHeader, element_size) == 8);
static_assert(offsetof(PhysicalAccessHeader, count) == 12);
[[nodiscard]] constexpr bool is_supported_physical_width(std::uint32_t width) noexcept {
return width == 1 || width == 2 || width == 4;
}
[[nodiscard]] constexpr bool is_aligned_physical_access(
std::uint64_t address,
std::uint32_t width) noexcept {
return is_supported_physical_width(width) && address % width == 0;
}
}
constexpr wchar_t seavo_device_path[] = L"\\\\.\\SvIoCtrl_1_0_0";
constexpr char expected_driver_hash[] =
"9ade632e54c3f5e8c75eaf636f2910bad3a8a07d6f078e48c9641d3af1fe811c";
std::atomic_uint64_t service_instance{0};
class ScopedFileHandle final {
public:
ScopedFileHandle() = default;
ScopedFileHandle(const ScopedFileHandle&) = delete;
ScopedFileHandle& operator=(const ScopedFileHandle&) = delete;
~ScopedFileHandle() {
if (handle_ != INVALID_HANDLE_VALUE) {
CloseHandle(handle_);
}
}
void reset(HANDLE handle) noexcept {
if (handle_ != INVALID_HANDLE_VALUE) {
CloseHandle(handle_);
}
handle_ = handle;
}
[[nodiscard]] HANDLE get() const noexcept {
return handle_;
}
[[nodiscard]] HANDLE release() noexcept {
const auto handle = handle_;
handle_ = INVALID_HANDLE_VALUE;
return handle;
}
private:
HANDLE handle_{INVALID_HANDLE_VALUE};
};
Error win32_error(const char* operation, DWORD error) {
return Error{
ErrorCode::service_error,
std::string(operation) + " failed with Win32 error " + std::to_string(error)};
}
class ScopedServiceHandle final {
public:
explicit ScopedServiceHandle(SC_HANDLE value = nullptr) noexcept : value_(value) {
}
ScopedServiceHandle(const ScopedServiceHandle&) = delete;
ScopedServiceHandle& operator=(const ScopedServiceHandle&) = delete;
~ScopedServiceHandle() {
if (value_ != nullptr) {
CloseServiceHandle(value_);
}
}
[[nodiscard]] SC_HANDLE get() const noexcept {
return value_;
}
[[nodiscard]] SC_HANDLE release() noexcept {
const auto value = value_;
value_ = nullptr;
return value;
}
private:
SC_HANDLE value_{};
};
class P104HardwareWriteGuard final {
public:
explicit P104HardwareWriteGuard(
std::function<bool()> stop_requested = {})
: process_lock_(detail::p104_hardware_writer_gate()) {
handle_ = CreateMutexW(
nullptr, FALSE, L"Global\\P2UNLOCK.HardwareWriter");
if (handle_ == nullptr) {
error_ = win32_error("Create hardware writer lock", GetLastError());
return;
}
const std::uint64_t started = GetTickCount64();
for (;;) {
const DWORD wait = WaitForSingleObject(handle_, 1000);
if (wait == WAIT_OBJECT_0 || wait == WAIT_ABANDONED) {
acquired_ = true;
return;
}
if (wait == WAIT_FAILED) {
error_ = win32_error("Acquire hardware writer lock", GetLastError());
break;
}
if (stop_requested && stop_requested()) {
error_ = Error{
ErrorCode::service_error,
"Hardware writer lock acquisition cancelled"};
break;
}
if (GetTickCount64() - started >= 120000) {
error_ = Error{
ErrorCode::service_error,
"Timed out waiting for the hardware writer lock"};
break;
}
}
CloseHandle(handle_);
handle_ = nullptr;
}
P104HardwareWriteGuard(const P104HardwareWriteGuard&) = delete;
P104HardwareWriteGuard& operator=(const P104HardwareWriteGuard&) = delete;
~P104HardwareWriteGuard() {
if (handle_ != nullptr) {
if (acquired_) {
ReleaseMutex(handle_);
}
CloseHandle(handle_);
}
}
[[nodiscard]] bool acquired() const noexcept {
return acquired_;
}
[[nodiscard]] const Error& error() const noexcept {
return error_;
}
private:
std::unique_lock<std::recursive_mutex> process_lock_;
HANDLE handle_{};
bool acquired_{};
Error error_{ErrorCode::service_error, "Hardware writer lock failed"};
};
std::string narrow_path(const std::wstring& value) {
return std::string(value.begin(), value.end());
}
Result<std::wstring> ensure_default_driver_available(const std::wstring& requested_path) {
std::error_code ec;
const std::filesystem::path requested(requested_path);
if (std::filesystem::exists(requested, ec) && !ec) {
return Result<std::wstring>{requested_path};
}
if (requested_path != kDefaultDriverPath) {
return Result<std::wstring>{{Error{
ErrorCode::invalid_configuration,
"Seavo driver not found at " + narrow_path(requested_path) +
"; automatic installation only applies to the default driver path"}}};
}
wchar_t module_path[MAX_PATH]{};
const DWORD length = GetModuleFileNameW(nullptr, module_path, MAX_PATH);
if (length == 0 || length >= MAX_PATH) {
return Result<std::wstring>{{win32_error(
"Resolve P2UNLOCK executable path", GetLastError())}};
}
const std::filesystem::path bundled =
std::filesystem::path(std::wstring(module_path, length)).parent_path() /
L"drivers" / L"SvIoCtrlx64.sys";
ec.clear();
if (!std::filesystem::exists(bundled, ec) || ec) {
return Result<std::wstring>{{Error{
ErrorCode::invalid_configuration,
"Seavo driver is missing from the default path and no bundled copy was "
"found next to P2UNLOCK.exe at " + narrow_path(bundled.wstring())}}};
}
ec.clear();
std::filesystem::create_directories(requested.parent_path(), ec);
if (ec) {
return Result<std::wstring>{{Error{
ErrorCode::service_error,
"Could not create the Seavo driver directory: " + ec.message()}}};
}
if (!CopyFileW(bundled.c_str(), requested.c_str(), FALSE)) {
return Result<std::wstring>{{win32_error(
"Install bundled Seavo driver", GetLastError())}};
}
return Result<std::wstring>{requested_path};
}
Error ntstatus_error(const char* operation, NTSTATUS status) {
return Error{
ErrorCode::service_error,
std::string(operation) + " failed with NTSTATUS " +
std::to_string(static_cast<unsigned long>(status))};
}
Error validate_access(std::uint64_t address, std::uint32_t width) {
if (!seavo::is_supported_physical_width(width)) {
return Error{ErrorCode::invalid_argument, "Physical access width must be 1, 2, or 4 bytes"};
}
if (!seavo::is_aligned_physical_access(address, width)) {
return Error{ErrorCode::invalid_argument, "Physical access address is not naturally aligned"};
}
return Error{};
}
std::wstring resolve_driver_path(const std::wstring& path, Error& error) {
std::wstring result(512, L'\0');
DWORD length = GetFullPathNameW(path.c_str(), static_cast<DWORD>(result.size()), result.data(), nullptr);
if (length == 0) {
error = win32_error("Resolve driver path", GetLastError());
return {};
}
if (length >= result.size()) {
result.resize(static_cast<std::size_t>(length) + 1);
length = GetFullPathNameW(path.c_str(), static_cast<DWORD>(result.size()), result.data(), nullptr);
if (length == 0 || length >= result.size()) {
error = win32_error("Resolve driver path", GetLastError());
return {};
}
}
result.resize(length);
return result;
}
class ScopedBcryptAlgorithm final {
public:
ScopedBcryptAlgorithm() = default;
ScopedBcryptAlgorithm(const ScopedBcryptAlgorithm&) = delete;
ScopedBcryptAlgorithm& operator=(const ScopedBcryptAlgorithm&) = delete;
~ScopedBcryptAlgorithm() {
if (value_ != nullptr) {
BCryptCloseAlgorithmProvider(value_, 0);
}
}
BCRYPT_ALG_HANDLE* put() noexcept {
return &value_;
}
BCRYPT_ALG_HANDLE get() const noexcept {
return value_;
}
private:
BCRYPT_ALG_HANDLE value_{};
};
class ScopedBcryptHash final {
public:
ScopedBcryptHash() = default;
ScopedBcryptHash(const ScopedBcryptHash&) = delete;
ScopedBcryptHash& operator=(const ScopedBcryptHash&) = delete;
~ScopedBcryptHash() {
if (value_ != nullptr) {
BCryptDestroyHash(value_);
}
}
BCRYPT_HASH_HANDLE* put() noexcept {
return &value_;
}
BCRYPT_HASH_HANDLE get() const noexcept {
return value_;
}
private:
BCRYPT_HASH_HANDLE value_{};
};
Result<void> verify_driver_hash(const std::wstring& path, ScopedFileHandle& file) {
file.reset(CreateFileW(
path.c_str(),
GENERIC_READ,
FILE_SHARE_READ,
nullptr,
OPEN_EXISTING,
FILE_ATTRIBUTE_NORMAL | FILE_FLAG_SEQUENTIAL_SCAN,
nullptr));
if (file.get() == INVALID_HANDLE_VALUE) {
return Result<void>{{win32_error("Open Seavo driver file", GetLastError())}};
}
ScopedBcryptAlgorithm algorithm;
std::vector<UCHAR> hash_object;
ScopedBcryptHash hash;
std::array<UCHAR, 32> digest{};
Error failure{};
DWORD object_length = 0;
DWORD digest_length = 0;
DWORD property_bytes = 0;
auto status = BCryptOpenAlgorithmProvider(
algorithm.put(), BCRYPT_SHA256_ALGORITHM, nullptr, 0);
if (status < 0) {
failure = ntstatus_error("Open SHA-256 provider", status);
}
if (failure.code == ErrorCode::none) {
status = BCryptGetProperty(
algorithm.get(),
BCRYPT_OBJECT_LENGTH,
reinterpret_cast<PUCHAR>(&object_length),
sizeof(object_length),
&property_bytes,
0);
if (status < 0) {
failure = ntstatus_error("Read SHA-256 object size", status);
}
}
if (failure.code == ErrorCode::none) {
status = BCryptGetProperty(
algorithm.get(),
BCRYPT_HASH_LENGTH,
reinterpret_cast<PUCHAR>(&digest_length),
sizeof(digest_length),
&property_bytes,
0);
if (status < 0 || digest_length != digest.size()) {
failure = status < 0
? ntstatus_error("Read SHA-256 digest size", status)
: Error{ErrorCode::service_error, "The SHA-256 digest has an unexpected size"};
}
}
if (failure.code == ErrorCode::none) {
hash_object.resize(object_length);
status = BCryptCreateHash(
algorithm.get(),
hash.put(),
hash_object.data(),
object_length,
nullptr,
0,
0);
if (status < 0) {
failure = ntstatus_error("Create SHA-256 hash", status);
}
}
if (failure.code == ErrorCode::none) {
std::array<UCHAR, 64 * 1024> buffer{};
for (;;) {
DWORD bytes_read = 0;
if (!ReadFile(file.get(), buffer.data(), static_cast<DWORD>(buffer.size()), &bytes_read, nullptr)) {
failure = win32_error("Read Seavo driver file", GetLastError());
break;
}
if (bytes_read == 0) {
break;
}
status = BCryptHashData(hash.get(), buffer.data(), bytes_read, 0);
if (status < 0) {
failure = ntstatus_error("Hash Seavo driver file", status);
break;
}
}
}
if (failure.code == ErrorCode::none) {
status = BCryptFinishHash(hash.get(), digest.data(), digest_length, 0);
if (status < 0) {
failure = ntstatus_error("Finish Seavo driver hash", status);
}
}
if (failure.code != ErrorCode::none) {
return Result<void>{{failure}};
}
constexpr char digits[] = "0123456789abcdef";
std::string actual_hash;
actual_hash.reserve(digest.size() * 2);
for (const auto byte : digest) {
actual_hash.push_back(digits[byte >> 4]);
actual_hash.push_back(digits[byte & 0x0F]);
}
if (actual_hash != expected_driver_hash) {
return Result<void>{{Error{
ErrorCode::unsupported,
"The Seavo driver SHA-256 does not match the bundled binary"}}};
}
return Result<void>{};
}
void append_cleanup_error(std::string& message, const char* operation, DWORD error) {
if (!message.empty()) {
message += "; ";
}
message += operation;
message += " failed with Win32 error ";
message += std::to_string(error);
}
std::string stop_and_delete_service(SC_HANDLE service) {
std::string errors;
SERVICE_STATUS_PROCESS status{};
DWORD status_bytes = 0;
bool stopped = false;
if (QueryServiceStatusEx(
service,
SC_STATUS_PROCESS_INFO,
reinterpret_cast<LPBYTE>(&status),
sizeof(status),
&status_bytes)) {
stopped = status.dwCurrentState == SERVICE_STOPPED;
} else {
append_cleanup_error(errors, "Query Seavo service before stop", GetLastError());
}
if (!stopped) {
SERVICE_STATUS control_status{};
if (!ControlService(service, SERVICE_CONTROL_STOP, &control_status)) {
const auto error = GetLastError();
if (error != ERROR_SERVICE_NOT_ACTIVE &&
error != ERROR_SERVICE_CANNOT_ACCEPT_CTRL) {
append_cleanup_error(errors, "Stop Seavo service", error);
}
}
const auto deadline = GetTickCount64() + 15000;
for (;;) {
if (!QueryServiceStatusEx(
service,
SC_STATUS_PROCESS_INFO,
reinterpret_cast<LPBYTE>(&status),
sizeof(status),
&status_bytes)) {
append_cleanup_error(errors, "Query Seavo service stop state", GetLastError());
break;
}
if (status.dwCurrentState == SERVICE_STOPPED) {
break;
}
if (GetTickCount64() >= deadline) {
append_cleanup_error(errors, "Wait for Seavo service stop", ERROR_TIMEOUT);
break;
}
Sleep(100);
}
}
if (!DeleteService(service)) {
append_cleanup_error(errors, "Delete Seavo service", GetLastError());
}
return errors;
}
constexpr DWORD kMaximumServiceEnumerationBytes = 4u * 1024u * 1024u;
constexpr DWORD kMaximumServiceConfigBytes = 64u * 1024u;
bool seavo_service_owner_pid(std::wstring_view name, DWORD& process_id) {
constexpr std::wstring_view prefix = L"P2UNLOCKSeavo_";
if (name.size() <= prefix.size() ||
name.substr(0, prefix.size()) != prefix) {
return false;
}
std::size_t position = prefix.size();
std::uint64_t value = 0;
std::size_t digits = 0;
while (position < name.size() &&
name[position] >= L'0' && name[position] <= L'9') {
const auto digit = static_cast<std::uint64_t>(name[position] - L'0');
const auto maximum = static_cast<std::uint64_t>(
std::numeric_limits<DWORD>::max());
if (value > maximum / 10u ||
(value == maximum / 10u && digit > maximum % 10u)) {
return false;
}
value = value * 10u + digit;
++position;
++digits;
}
if (digits == 0 || value == 0 ||
position >= name.size() || name[position] != L'_') {
return false;
}
++position;
std::size_t instance_digits = 0;
while (position < name.size() &&
name[position] >= L'0' && name[position] <= L'9') {
++position;
++instance_digits;
}
if (instance_digits == 0 || position != name.size()) {
return false;
}
process_id = static_cast<DWORD>(value);
return true;
}
bool process_is_definitely_dead(DWORD process_id) {
if (process_id == 0 || process_id == GetCurrentProcessId()) {
return false;
}
const HANDLE process = OpenProcess(
SYNCHRONIZE | PROCESS_QUERY_LIMITED_INFORMATION, FALSE, process_id);
if (process == nullptr) {
return GetLastError() == ERROR_INVALID_PARAMETER;
}
const DWORD state = WaitForSingleObject(process, 0);
CloseHandle(process);
return state == WAIT_OBJECT_0;
}
bool seavo_service_image_matches(SC_HANDLE service) {
DWORD needed = 0;
if (QueryServiceConfigW(service, nullptr, 0, &needed) ||
needed == 0 || needed > kMaximumServiceConfigBytes) {
return false;
}
std::vector<std::uint8_t> buffer(needed);
auto* config = reinterpret_cast<LPQUERY_SERVICE_CONFIGW>(buffer.data());
DWORD written = 0;
if (!QueryServiceConfigW(service, config, needed, &written)) {
return false;
}
std::wstring_view path = config->lpBinaryPathName != nullptr
? std::wstring_view(config->lpBinaryPathName)
: std::wstring_view{};
if (path.size() >= 2 && path.front() == L'"' && path.back() == L'"') {
path = path.substr(1, path.size() - 2);
}
const auto separator = path.find_last_of(L"\\/");
const auto file_name = separator == std::wstring_view::npos
? path
: path.substr(separator + 1);
return _wcsicmp(std::wstring(file_name).c_str(), L"SvIoCtrlx64.sys") == 0;
}
std::size_t reap_orphaned_seavo_services() {
const ScopedServiceHandle manager(OpenSCManagerW(
nullptr, nullptr, SC_MANAGER_CONNECT | SC_MANAGER_ENUMERATE_SERVICE));
if (manager.get() == nullptr) {
return 0;
}
std::size_t reaped = 0;
DWORD resume = 0;
DWORD buffer_size = 64u * 1024u;
for (unsigned attempt = 0; attempt < 16; ++attempt) {
if (buffer_size > kMaximumServiceEnumerationBytes) {
break;
}
std::vector<std::uint8_t> buffer(buffer_size);
DWORD needed = 0;
DWORD returned = 0;
const BOOL enumerated = EnumServicesStatusExW(
manager.get(),
SC_ENUM_PROCESS_INFO,
SERVICE_KERNEL_DRIVER,
SERVICE_STATE_ALL,
buffer.data(),
buffer_size,
&needed,
&returned,
&resume,
nullptr);
const DWORD enumeration_error =
enumerated != FALSE ? ERROR_SUCCESS : GetLastError();
auto* services = reinterpret_cast<LPENUM_SERVICE_STATUS_PROCESSW>(
buffer.data());
for (DWORD index = 0; index < returned; ++index) {
const auto& entry = services[index];
DWORD process_id = 0;
if (entry.lpServiceName == nullptr ||
!seavo_service_owner_pid(entry.lpServiceName, process_id) ||
!process_is_definitely_dead(process_id)) {
continue;
}
ScopedServiceHandle service(OpenServiceW(
manager.get(),
entry.lpServiceName,
SERVICE_STOP | DELETE | SERVICE_QUERY_STATUS |
SERVICE_QUERY_CONFIG));
if (service.get() == nullptr) {
continue;
}
if (!seavo_service_image_matches(service.get())) {
continue;
}
static_cast<void>(stop_and_delete_service(service.get()));
++reaped;
}
if (enumerated != FALSE) {
break;
}
if (enumeration_error != ERROR_MORE_DATA) {
break;
}
if (needed > buffer_size) {
buffer_size = needed;
} else {
if (buffer_size > kMaximumServiceEnumerationBytes / 2u) {
break;
}
buffer_size *= 2u;
}
}
return reaped;
}
}
SeavoBackend::SeavoBackend(HANDLE device, SC_HANDLE manager, SC_HANDLE service) noexcept
: device_(device),
manager_(manager),
service_(service) {
}
SeavoBackend::~SeavoBackend() {
static_cast<void>(close());
}
Result<std::unique_ptr<SeavoBackend>> SeavoBackend::load(const std::wstring& driver_path) {
const auto available_driver = ensure_default_driver_available(driver_path);
if (!available_driver.has_value()) {
return Result<std::unique_ptr<SeavoBackend>>{{available_driver.error()}};
}
Error path_error{};
const auto resolved_driver_path = resolve_driver_path(available_driver.get(), path_error);
if (path_error.code != ErrorCode::none) {
return Result<std::unique_ptr<SeavoBackend>>{{path_error}};
}
ScopedFileHandle verified_driver_file;
const auto hash_result = verify_driver_hash(resolved_driver_path, verified_driver_file);
if (!hash_result.has_value()) {
return Result<std::unique_ptr<SeavoBackend>>{{hash_result.error()}};
}
constexpr ULONGLONG existing_device_wait_ms = 2000;
constexpr ULONGLONG orphaned_service_wait_ms = 10000;
ULONGLONG existing_device_deadline =
GetTickCount64() + existing_device_wait_ms;
bool orphan_cleanup_attempted = false;
for (;;) {
const auto existing_device = CreateFileW(
seavo_device_path,
GENERIC_READ | GENERIC_WRITE,
FILE_SHARE_READ | FILE_SHARE_WRITE,
nullptr,
OPEN_EXISTING,
FILE_ATTRIBUTE_NORMAL,
nullptr);
if (existing_device != INVALID_HANDLE_VALUE) {
if (!CloseHandle(existing_device)) {
return Result<std::unique_ptr<SeavoBackend>>{{win32_error(
"Close existing Seavo device", GetLastError())}};
}
if (!orphan_cleanup_attempted) {
orphan_cleanup_attempted = true;
if (reap_orphaned_seavo_services() != 0) {
existing_device_deadline =
GetTickCount64() + orphaned_service_wait_ms;
}
}
if (GetTickCount64() >= existing_device_deadline) {
return Result<std::unique_ptr<SeavoBackend>>{{Error{
ErrorCode::unsupported,
"A Seavo device remained present for 2 seconds; refusing to replace its driver"}}};
}
Sleep(100);
continue;
}
const auto existing_device_error = GetLastError();
if (existing_device_error != ERROR_FILE_NOT_FOUND &&
existing_device_error != ERROR_PATH_NOT_FOUND) {
return Result<std::unique_ptr<SeavoBackend>>{{win32_error(
"Check existing Seavo device", existing_device_error)}};
}
break;
}
ScopedServiceHandle manager(OpenSCManagerW(
nullptr, nullptr, SC_MANAGER_CONNECT | SC_MANAGER_CREATE_SERVICE));
if (manager.get() == nullptr) {
return Result<std::unique_ptr<SeavoBackend>>{{win32_error("Open Service Control Manager", GetLastError())}};
}
const auto service_image_path = L"\\??\\" + resolved_driver_path;
const auto creation = detail::create_service_with_collision_retry(
[&] {
const auto service_name = L"P2UNLOCKSeavo_" +
std::to_wstring(GetCurrentProcessId()) + L"_" +
std::to_wstring(service_instance.fetch_add(1));
const auto service = CreateServiceW(
manager.get(),
service_name.c_str(),
service_name.c_str(),
SERVICE_START | SERVICE_STOP | DELETE | SERVICE_QUERY_STATUS,
SERVICE_KERNEL_DRIVER,
SERVICE_DEMAND_START,
SERVICE_ERROR_NORMAL,
service_image_path.c_str(),
nullptr,
nullptr,
nullptr,
nullptr,
nullptr);
const DWORD error =
service == nullptr ? GetLastError() : ERROR_SUCCESS;
return std::pair<SC_HANDLE, DWORD>{service, error};
},
ERROR_SERVICE_EXISTS,
32);
ScopedServiceHandle service(creation.first);
if (service.get() == nullptr) {
return Result<std::unique_ptr<SeavoBackend>>{{
win32_error("Create temporary Seavo service", creation.second)}};
}
if (!StartServiceW(service.get(), 0, nullptr)) {
const auto error = GetLastError();
std::string message = win32_error("Start Seavo driver service", error).message;
if (!DeleteService(service.get())) {
append_cleanup_error(message, "Delete failed driver service", GetLastError());
}
return Result<std::unique_ptr<SeavoBackend>>{{Error{ErrorCode::service_error, message}}};
}
SERVICE_STATUS_PROCESS status{};
DWORD status_bytes = 0;
const auto deadline = GetTickCount64() + 15000;
for (;;) {
if (!QueryServiceStatusEx(
service.get(),
SC_STATUS_PROCESS_INFO,
reinterpret_cast<LPBYTE>(&status),
sizeof(status),
&status_bytes)) {
const auto error = GetLastError();
std::string message = win32_error("Query Seavo service state", error).message;
const auto cleanup = stop_and_delete_service(service.get());
if (!cleanup.empty()) {
message += "; cleanup: ";
message += cleanup;
}
return Result<std::unique_ptr<SeavoBackend>>{{Error{ErrorCode::service_error, message}}};
}
if (status.dwCurrentState == SERVICE_RUNNING) {
break;
}
if (status.dwCurrentState != SERVICE_START_PENDING || GetTickCount64() >= deadline) {
std::string message = "Seavo service failed to start (Win32 exit " +
std::to_string(status.dwWin32ExitCode) + ")";
const auto cleanup = stop_and_delete_service(service.get());
if (!cleanup.empty()) {
message += "; cleanup: ";
message += cleanup;
}
return Result<std::unique_ptr<SeavoBackend>>{{Error{ErrorCode::service_error, message}}};
}
Sleep(100);
}
ScopedFileHandle device;
device.reset(CreateFileW(
seavo_device_path,
GENERIC_READ | GENERIC_WRITE,
FILE_SHARE_READ | FILE_SHARE_WRITE,
nullptr,
OPEN_EXISTING,
FILE_ATTRIBUTE_NORMAL,
nullptr));
if (device.get() == INVALID_HANDLE_VALUE) {
const auto error = GetLastError();
std::string message = win32_error("Open Seavo device after driver start", error).message;
const auto cleanup = stop_and_delete_service(service.get());
if (!cleanup.empty()) {
message += "; cleanup: ";
message += cleanup;
}
return Result<std::unique_ptr<SeavoBackend>>{{Error{ErrorCode::service_error, message}}};
}
return Result<std::unique_ptr<SeavoBackend>>{
std::unique_ptr<SeavoBackend>(new SeavoBackend(
device.release(), manager.release(), service.release()))};
}
Result<void> SeavoBackend::close() {
std::string cleanup_errors;
if (device_ != INVALID_HANDLE_VALUE) {
if (!CloseHandle(device_)) {
append_cleanup_error(cleanup_errors, "Close Seavo device", GetLastError());
}
device_ = INVALID_HANDLE_VALUE;
}
if (service_ != nullptr) {
const auto service_errors = stop_and_delete_service(service_);
if (!service_errors.empty()) {
if (!cleanup_errors.empty()) {
cleanup_errors += "; ";
}
cleanup_errors += service_errors;
}
if (!CloseServiceHandle(service_)) {
append_cleanup_error(cleanup_errors, "Close Seavo service handle", GetLastError());
}
service_ = nullptr;
}
if (manager_ != nullptr) {
if (!CloseServiceHandle(manager_)) {
append_cleanup_error(cleanup_errors, "Close service manager handle", GetLastError());
}
manager_ = nullptr;
}
if (!cleanup_errors.empty()) {
return Result<void>{{Error{ErrorCode::service_error, cleanup_errors}}};
}
return Result<void>{};
}
Result<std::uint32_t> SeavoBackend::read_physical(
std::uint64_t address,
std::uint32_t width) const {
const auto validation = validate_access(address, width);
if (validation.code != ErrorCode::none) {
return Result<std::uint32_t>{{validation}};
}
seavo::PhysicalAccessHeader request{address, width, 1};
std::array<std::byte, sizeof(std::uint32_t)> output{};
DWORD bytes_returned = 0;
if (!DeviceIoControl(
device_,
seavo::physical_read_ioctl,
&request,
sizeof(request),
output.data(),
width,
&bytes_returned,
nullptr)) {
return Result<std::uint32_t>{{win32_error("Read physical memory", GetLastError())}};
}
if (bytes_returned != width) {
return Result<std::uint32_t>{{Error{
ErrorCode::service_error,
"Seavo physical read returned an unexpected number of bytes"}}};
}
std::uint32_t value = 0;
std::memcpy(&value, output.data(), width);
return Result<std::uint32_t>{value};
}
Result<void> SeavoBackend::write_physical(
std::uint64_t address,
std::uint32_t width,
std::uint32_t value) const {
const auto validation = validate_access(address, width);
if (validation.code != ErrorCode::none) {
return Result<void>{{validation}};
}
std::array<std::byte, seavo::physical_access_header_size + sizeof(value)> input{};
const seavo::PhysicalAccessHeader request{address, width, 1};
std::memcpy(input.data(), &request, sizeof(request));
std::memcpy(input.data() + sizeof(request), &value, width);
DWORD bytes_returned = 0;
if (!DeviceIoControl(
device_,
seavo::physical_write_ioctl,
input.data(),
static_cast<DWORD>(sizeof(request) + width),
nullptr,
0,
&bytes_returned,
nullptr)) {
return Result<void>{{win32_error("Write physical memory", GetLastError())}};
}
if (bytes_returned != 0) {
return Result<void>{{Error{
ErrorCode::service_error,
"Seavo physical write returned an unexpected number of bytes"}}};
}
return Result<void>{};
}
}
namespace pseries::platform {
namespace {
Result<std::uint32_t> read_config_value(
const SeavoBackend& backend,
std::span<const McfgAllocation> allocations,
const PciBdf& bdf,
std::uint16_t offset,
std::uint8_t width) {
const auto address = pci_ecam_address(allocations, bdf, offset, width);
if (!address.has_value()) {
return Result<std::uint32_t>{{address.error()}};
}
return backend.read_physical(address.get(), width);
}
bool absent_device(std::uint32_t value) noexcept {
return value == 0 || value == 0xFFFFFFFFu;
}
}
Result<PciLinkInspection> inspect_pcie_link(
const SeavoBackend& backend,
std::span<const McfgAllocation> allocations,
const PciBdf& bdf) {
const auto read_dword = [&backend, allocations, &bdf](
std::uint16_t offset) -> Result<std::uint32_t> {
return read_config_value(backend, allocations, bdf, offset, 4);
};
const auto identity = read_dword(0);
if (!identity.has_value()) {
return Result<PciLinkInspection>{{identity.error()}};
}
const auto vendor_id = static_cast<std::uint16_t>(identity.get() & 0xFFFFu);
const auto device_id = static_cast<std::uint16_t>(identity.get() >> 16);
if (vendor_id == 0xFFFFu || device_id == 0xFFFFu) {
return Result<PciLinkInspection>{{Error{
ErrorCode::hardware_not_found,
"No PCI device is present at the resolved BDF"}}};
}
const auto link = read_pcie_link_information(read_dword);
if (!link.has_value()) {
return Result<PciLinkInspection>{{link.error()}};
}
return Result<PciLinkInspection>{{PciLinkInspection{
vendor_id,
device_id,
link.get()}}};
}
Result<PciUpstreamBridge> find_upstream_pcie_bridge(
const SeavoBackend& backend,
std::span<const McfgAllocation> allocations,
const PciBdf& gpu_bdf) {
if (!gpu_bdf.is_valid()) {
return Result<PciUpstreamBridge>{{Error{
ErrorCode::invalid_argument,
"GPU PCI BDF is invalid"}}};
}
std::optional<PciUpstreamBridge> matched;
for (std::uint16_t bus = 0; bus <= gpu_bdf.bus; ++bus) {
for (std::uint32_t device = 0; device < 32; ++device) {
for (std::uint32_t function = 0; function < 8; ++function) {
const PciBdf candidate{
gpu_bdf.domain,
static_cast<std::uint8_t>(bus),
static_cast<std::uint8_t>(device),
static_cast<std::uint8_t>(function)};
if (candidate.bus == gpu_bdf.bus &&
candidate.device == gpu_bdf.device &&
candidate.function == gpu_bdf.function) {
continue;
}
const auto identity = read_config_value(
backend, allocations, candidate, 0x00, 4);
if (!identity.has_value() || absent_device(identity.get())) {
continue;
}
const auto header_word = read_config_value(
backend, allocations, candidate, 0x0C, 4);
if (!header_word.has_value()) {
continue;
}
const auto header = (header_word.get() >> 16) & 0xFFu;
if ((header & 0x7Fu) != 0x01u) {
continue;
}
const auto buses = read_config_value(
backend, allocations, candidate, 0x18, 4);
if (!buses.has_value()) {
continue;
}
const auto primary_bus = static_cast<std::uint8_t>(buses.get() & 0xFFu);
const auto secondary_bus =
static_cast<std::uint8_t>((buses.get() >> 8) & 0xFFu);
const auto subordinate_bus =
static_cast<std::uint8_t>((buses.get() >> 16) & 0xFFu);
if (primary_bus != candidate.bus ||
secondary_bus <= primary_bus ||
secondary_bus != gpu_bdf.bus ||
subordinate_bus < gpu_bdf.bus) {
continue;
}
const PciUpstreamBridge bridge{
candidate,
static_cast<std::uint16_t>(identity.get() & 0xFFFFu),
static_cast<std::uint16_t>(identity.get() >> 16)};
if (bridge.vendor_id == 0xFFFFu || bridge.device_id == 0xFFFFu) {
continue;
}
if (matched.has_value()) {
return Result<PciUpstreamBridge>{{Error{
ErrorCode::unsupported,
"More than one upstream PCI bridge matches the GPU bus"}}};
}
matched = bridge;
}
}
}
if (!matched.has_value()) {
return Result<PciUpstreamBridge>{{Error{
ErrorCode::hardware_not_found,
"Could not find an upstream PCI bridge for the GPU bus"}}};
}
return Result<PciUpstreamBridge>{*matched};
}
}
namespace pseries::platform {
namespace {
class DeviceInfoSet final {
public:
explicit DeviceInfoSet(HDEVINFO value) noexcept : value_(value) {
}
DeviceInfoSet(const DeviceInfoSet&) = delete;
DeviceInfoSet& operator=(const DeviceInfoSet&) = delete;
~DeviceInfoSet() {
if (value_ != INVALID_HANDLE_VALUE) {
SetupDiDestroyDeviceInfoList(value_);
}
}
[[nodiscard]] HDEVINFO get() const noexcept {
return value_;
}
private:
HDEVINFO value_;
};
constexpr DWORD kMaximumPciInstanceIdChars = 4096;
Result<std::wstring> get_device_instance_id(HDEVINFO devices, SP_DEVINFO_DATA& device) {
DWORD required = 0;
if (SetupDiGetDeviceInstanceIdW(devices, &device, nullptr, 0, &required)) {
return Result<std::wstring>{{Error{
ErrorCode::service_error,
"Windows returned an empty PCI device instance ID"}}};
}
const DWORD size_error = GetLastError();
if (size_error != ERROR_INSUFFICIENT_BUFFER || required == 0) {
return Result<std::wstring>{{win32_error("Read PCI device instance ID", size_error)}};
}
if (required > kMaximumPciInstanceIdChars) {
return Result<std::wstring>{{Error{
ErrorCode::invalid_configuration,
"PCI device instance ID exceeds the size limit"}}};
}
std::wstring instance_id(required, L'\0');
if (!SetupDiGetDeviceInstanceIdW(
devices,
&device,
instance_id.data(),
required,
&required)) {
return Result<std::wstring>{{win32_error("Read PCI device instance ID", GetLastError())}};
}
const auto terminator = instance_id.find(L'\0');
if (terminator == std::wstring::npos) {
return Result<std::wstring>{{Error{
ErrorCode::service_error,
"Windows returned a non-terminated PCI device instance ID"}}};
}
instance_id.resize(terminator);
return Result<std::wstring>{std::move(instance_id)};
}
constexpr DWORD kMaximumPciPropertyBytes = 64u * 1024u;
Result<std::wstring> get_optional_device_property(
HDEVINFO devices,
SP_DEVINFO_DATA& device,
DWORD property,
const char* property_name) {
DWORD property_type = 0;
DWORD required_bytes = 0;
if (!SetupDiGetDeviceRegistryPropertyW(
devices,
&device,
property,
&property_type,
nullptr,
0,
&required_bytes)) {
const auto error = GetLastError();
if (error == ERROR_INVALID_DATA) {
return Result<std::wstring>{std::wstring{}};
}
if (error != ERROR_INSUFFICIENT_BUFFER || required_bytes == 0) {
return Result<std::wstring>{{win32_error(property_name, error)}};
}
}
if (required_bytes > kMaximumPciPropertyBytes) {
return Result<std::wstring>{{Error{
ErrorCode::invalid_configuration,
std::string(property_name) + " is too large"}}};
}
std::vector<wchar_t> buffer(required_bytes / sizeof(wchar_t) + 1, L'\0');
if (!SetupDiGetDeviceRegistryPropertyW(
devices,
&device,
property,
&property_type,
reinterpret_cast<PBYTE>(buffer.data()),
static_cast<DWORD>(buffer.size() * sizeof(wchar_t)),
&required_bytes)) {
return Result<std::wstring>{{win32_error(property_name, GetLastError())}};
}
if (property_type != REG_SZ && property_type != REG_EXPAND_SZ) {
return Result<std::wstring>{{Error{
ErrorCode::unsupported,
std::string(property_name) + " is not a string property"}}};
}
return Result<std::wstring>{std::wstring(buffer.data())};
}
Result<DWORD> get_required_device_dword_property(
HDEVINFO devices,
SP_DEVINFO_DATA& device,
DWORD property,
const char* property_name) {
DWORD property_type = 0;
DWORD required_bytes = 0;
if (SetupDiGetDeviceRegistryPropertyW(
devices,
&device,
property,
&property_type,
nullptr,
0,
&required_bytes)) {
return Result<DWORD>{{Error{
ErrorCode::service_error,
std::string(property_name) + " unexpectedly returned an empty value"}}};
}
const auto first_error = GetLastError();
if (first_error != ERROR_INSUFFICIENT_BUFFER || required_bytes != sizeof(DWORD)) {
return Result<DWORD>{{win32_error(property_name, first_error)}};
}
DWORD value = 0;
DWORD returned_bytes = 0;
if (!SetupDiGetDeviceRegistryPropertyW(
devices,
&device,
property,
&property_type,
reinterpret_cast<PBYTE>(&value),
sizeof(value),
&returned_bytes)) {
return Result<DWORD>{{win32_error(property_name, GetLastError())}};
}
if (property_type != REG_DWORD || returned_bytes != sizeof(value)) {
return Result<DWORD>{{Error{
ErrorCode::unsupported,
std::string(property_name) + " is not a DWORD property"}}};
}
return Result<DWORD>{value};
}
std::wstring read_optional_driver_registry_string(
HKEY key,
const wchar_t* value_name) {
DWORD value_type = 0;
DWORD required_bytes = 0;
const LONG query = RegQueryValueExW(
key, value_name, nullptr, &value_type, nullptr, &required_bytes);
if (query != ERROR_SUCCESS ||
(value_type != REG_SZ && value_type != REG_EXPAND_SZ) ||
required_bytes < sizeof(wchar_t) ||
required_bytes > kMaximumPciPropertyBytes) {
return {};
}
std::vector<wchar_t> buffer(
static_cast<std::size_t>(required_bytes / sizeof(wchar_t)) + 1, L'\0');
DWORD returned_bytes = static_cast<DWORD>(buffer.size() * sizeof(wchar_t));
DWORD returned_type = 0;
const LONG read = RegQueryValueExW(
key,
value_name,
nullptr,
&returned_type,
reinterpret_cast<LPBYTE>(buffer.data()),
&returned_bytes);
if (read != ERROR_SUCCESS ||
(returned_type != REG_SZ && returned_type != REG_EXPAND_SZ)) {
return {};
}
const auto returned_chars = std::min(
buffer.size(), static_cast<std::size_t>(returned_bytes / sizeof(wchar_t)));
const auto end = std::find(buffer.begin(), buffer.begin() + returned_chars, L'\0');
return std::wstring(buffer.begin(), end);
}
struct PciDriverMetadata {
std::wstring registry_key;
std::wstring version;
std::wstring provider;
std::wstring inf_path;
};
class ScopedRegistryKey final {
public:
explicit ScopedRegistryKey(HKEY value) noexcept : value_(value) {
}
ScopedRegistryKey(const ScopedRegistryKey&) = delete;
ScopedRegistryKey& operator=(const ScopedRegistryKey&) = delete;
~ScopedRegistryKey() {
if (value_ != nullptr && value_ != INVALID_HANDLE_VALUE) {
RegCloseKey(value_);
}
}
HKEY get() const noexcept {
return value_;
}
private:
HKEY value_{};
};
PciDriverMetadata read_pci_driver_metadata(
HDEVINFO devices,
SP_DEVINFO_DATA& device) {
PciDriverMetadata metadata{};
const auto registry_key = get_optional_device_property(
devices, device, SPDRP_DRIVER, "Read PCI driver registry key");
if (registry_key.has_value()) {
metadata.registry_key = registry_key.get();
}
const ScopedRegistryKey key(SetupDiOpenDevRegKey(
devices, &device, DICS_FLAG_GLOBAL, 0, DIREG_DRV, KEY_QUERY_VALUE));
if (key.get() == INVALID_HANDLE_VALUE || key.get() == nullptr) {
return metadata;
}
metadata.version = read_optional_driver_registry_string(key.get(), L"DriverVersion");
metadata.provider = read_optional_driver_registry_string(key.get(), L"ProviderName");
metadata.inf_path = read_optional_driver_registry_string(key.get(), L"InfPath");
return metadata;
}
Result<std::string> hardware_id_to_ascii(const std::wstring& instance_id) {
std::string result;
result.reserve(instance_id.size());
for (const auto character : instance_id) {
if (character > 0x7F) {
return Result<std::string>{{Error{
ErrorCode::invalid_argument,
"PCI instance ID contains non-ASCII characters"}}};
}
result.push_back(static_cast<char>(character));
}
return Result<std::string>{std::move(result)};
}
}
Result<std::vector<PciDeviceRecord>> enumerate_present_pci_devices() {
const DeviceInfoSet devices(SetupDiGetClassDevsW(
nullptr,
L"PCI",
nullptr,
DIGCF_ALLCLASSES | DIGCF_PRESENT));
if (devices.get() == INVALID_HANDLE_VALUE) {
return Result<std::vector<PciDeviceRecord>>{{win32_error(
"Enumerate present PCI devices", GetLastError())}};
}
std::vector<PciDeviceRecord> records;
for (DWORD index = 0;; ++index) {
SP_DEVINFO_DATA device{};
device.cbSize = sizeof(device);
if (!SetupDiEnumDeviceInfo(devices.get(), index, &device)) {
const auto error = GetLastError();
if (error == ERROR_NO_MORE_ITEMS) {
break;
}
return Result<std::vector<PciDeviceRecord>>{{win32_error(
"Enumerate PCI device entry", error)}};
}
const auto instance_id = get_device_instance_id(devices.get(), device);
if (!instance_id.has_value()) {
return Result<std::vector<PciDeviceRecord>>{{instance_id.error()}};
}
const auto ascii_id = hardware_id_to_ascii(instance_id.get());
if (!ascii_id.has_value()) {
return Result<std::vector<PciDeviceRecord>>{{ascii_id.error()}};
}
const auto identity = parse_pci_hardware_id(ascii_id.get());
if (!identity.has_value()) {
return Result<std::vector<PciDeviceRecord>>{{identity.error()}};
}
const auto bus_number = get_required_device_dword_property(
devices.get(),
device,
SPDRP_BUSNUMBER,
"Read PCI bus number");
if (!bus_number.has_value()) {
return Result<std::vector<PciDeviceRecord>>{{bus_number.error()}};
}
const auto address = get_required_device_dword_property(
devices.get(),
device,
SPDRP_ADDRESS,
"Read PCI device/function address");
if (!address.has_value()) {
return Result<std::vector<PciDeviceRecord>>{{address.error()}};
}
const auto bus_address = parse_windows_pci_address(bus_number.get(), address.get());
if (!bus_address.has_value()) {
return Result<std::vector<PciDeviceRecord>>{{bus_address.error()}};
}
const auto description = get_optional_device_property(
devices.get(),
device,
SPDRP_DEVICEDESC,
"Read PCI device description");
if (!description.has_value()) {
return Result<std::vector<PciDeviceRecord>>{{description.error()}};
}
const auto location = get_optional_device_property(
devices.get(),
device,
SPDRP_LOCATION_INFORMATION,
"Read PCI device location");
if (!location.has_value()) {
return Result<std::vector<PciDeviceRecord>>{{location.error()}};
}
PciDriverMetadata driver_metadata{};
if (pseries::is_supported_unlock_gpu(
identity.get().vendor_id, identity.get().device_id)) {
driver_metadata = read_pci_driver_metadata(devices.get(), device);
}
records.push_back(PciDeviceRecord{
identity.get(),
bus_address.get(),
instance_id.get(),
description.get(),
location.get(),
driver_metadata.registry_key,
driver_metadata.version,
driver_metadata.provider,
driver_metadata.inf_path});
}
return Result<std::vector<PciDeviceRecord>>{std::move(records)};
}
}
namespace pseries::platform {
namespace {
constexpr DWORD kPnpTimeoutMs = 30000;
constexpr DWORD kPnpPollMs = 200;
constexpr ULONG kCmProbDisabled = 22;
constexpr ULONG kDnHasProblem = 0x00000400;
struct DeviceStatus {
bool disabled{};
};
Result<std::wstring> device_instance_id(HDEVINFO devices, SP_DEVINFO_DATA& device) {
DWORD required = 0;
if (SetupDiGetDeviceInstanceIdW(devices, &device, nullptr, 0, &required)) {
return Result<std::wstring>{{Error{
ErrorCode::service_error,
"Windows returned an empty PCI device instance ID"}}};
}
const DWORD size_error = GetLastError();
if (size_error != ERROR_INSUFFICIENT_BUFFER || required == 0) {
return Result<std::wstring>{{win32_error(
"Read PCI device instance ID", size_error)}};
}
if (required > kMaximumPciInstanceIdChars) {
return Result<std::wstring>{{Error{
ErrorCode::invalid_configuration,
"PCI device instance ID exceeds the size limit"}}};
}
std::wstring value(required, L'\0');
if (!SetupDiGetDeviceInstanceIdW(
devices, &device, value.data(), required, &required)) {
return Result<std::wstring>{{win32_error(
"Read PCI device instance ID", GetLastError())}};
}
const auto terminator = value.find(L'\0');
if (terminator == std::wstring::npos) {
return Result<std::wstring>{{Error{
ErrorCode::service_error,
"Windows returned a non-terminated PCI device instance ID"}}};
}
value.resize(terminator);
return Result<std::wstring>{std::move(value)};
}
Result<bool> find_device(
HDEVINFO devices,
const std::wstring& instance_id,
SP_DEVINFO_DATA& match) {
for (DWORD index = 0;; ++index) {
SP_DEVINFO_DATA device{};
device.cbSize = sizeof(device);
if (!SetupDiEnumDeviceInfo(devices, index, &device)) {
const auto error = GetLastError();
if (error == ERROR_NO_MORE_ITEMS) {
return Result<bool>{false};
}
return Result<bool>{{win32_error("Enumerate PCI device entry", error)}};
}
const auto current_id = device_instance_id(devices, device);
if (!current_id.has_value()) {
return Result<bool>{{current_id.error()}};
}
if (_wcsicmp(current_id.get().c_str(), instance_id.c_str()) == 0) {
match = device;
return Result<bool>{true};
}
}
}
Result<DeviceStatus> read_status(DEVINST devnode) {
ULONG status = 0;
ULONG problem = 0;
const auto result = CM_Get_DevNode_Status(&status, &problem, devnode, 0);
if (result != CR_SUCCESS) {
return Result<DeviceStatus>{{Error{
ErrorCode::service_error,
"Could not read PCI device status (CONFIGRET " +
std::to_string(static_cast<unsigned long>(result)) + ")"}}};
}
return Result<DeviceStatus>{DeviceStatus{
(status & kDnHasProblem) != 0 && problem == kCmProbDisabled}};
}
Result<void> change_state(HDEVINFO devices, SP_DEVINFO_DATA& device, bool enable) {
SP_PROPCHANGE_PARAMS params{};
params.ClassInstallHeader.cbSize = sizeof(SP_CLASSINSTALL_HEADER);
params.ClassInstallHeader.InstallFunction = DIF_PROPERTYCHANGE;
params.StateChange = enable ? DICS_ENABLE : DICS_DISABLE;
params.Scope = DICS_FLAG_GLOBAL;
params.HwProfile = 0;
if (!SetupDiSetClassInstallParamsW(
devices,
&device,
reinterpret_cast<SP_CLASSINSTALL_HEADER*>(&params),
sizeof(params))) {
return Result<void>{{win32_error(
enable ? "Set PCI device enable parameters" : "Set PCI device disable parameters",
GetLastError())}};
}
if (!SetupDiCallClassInstaller(DIF_PROPERTYCHANGE, devices, &device)) {
return Result<void>{{win32_error(
enable ? "Enable PCI device" : "Disable PCI device",
GetLastError())}};
}
return Result<void>{};
}
}
Result<void> set_pci_device_enabled(
const std::wstring& instance_id,
bool enable,
bool wait_for_completion) {
if (instance_id.empty()) {
return Result<void>{{Error{
ErrorCode::invalid_argument,
"PCI device instance ID is empty"}}};
}
const DeviceInfoSet devices(SetupDiGetClassDevsW(
nullptr,
L"PCI",
nullptr,
DIGCF_ALLCLASSES | DIGCF_PRESENT));
if (devices.get() == INVALID_HANDLE_VALUE) {
return Result<void>{{win32_error(
"Enumerate PCI devices", GetLastError())}};
}
SP_DEVINFO_DATA device{};
device.cbSize = sizeof(device);
const auto found = find_device(devices.get(), instance_id, device);
if (!found.has_value()) {
return Result<void>{{found.error()}};
}
if (!found.get()) {
return Result<void>{{Error{
ErrorCode::hardware_not_found,
"The requested PCI device is not present"}}};
}
const auto initial = read_status(device.DevInst);
if (!initial.has_value()) {
return Result<void>{{initial.error()}};
}
if (initial.get().disabled == !enable) {
return Result<void>{};
}
const auto changed = change_state(devices.get(), device, enable);
if (!changed.has_value()) {
return changed;
}
if (!wait_for_completion) {
return Result<void>{};
}
const auto deadline = GetTickCount64() + kPnpTimeoutMs;
for (;;) {
const auto status = read_status(device.DevInst);
if (!status.has_value()) {
return Result<void>{{status.error()}};
}
if (status.get().disabled == !enable) {
return Result<void>{};
}
if (GetTickCount64() >= deadline) {
return Result<void>{{Error{
ErrorCode::service_error,
enable
? "Timed out waiting for the PCI device to enable"
: "Timed out waiting for the PCI device to disable"}}};
}
Sleep(kPnpPollMs);
}
}
}
namespace pseries::platform {
namespace {
constexpr DWORD fourcc(char first, char second, char third, char fourth) noexcept {
return (static_cast<DWORD>(first) << 24) |
(static_cast<DWORD>(second) << 16) |
(static_cast<DWORD>(third) << 8) |
static_cast<DWORD>(fourth);
}
constexpr DWORD kAcpiProvider = fourcc('A', 'C', 'P', 'I');
constexpr DWORD kMcfgTable = fourcc('G', 'F', 'C', 'M');
Error firmware_error(const char* operation, DWORD error) {
return Error{
ErrorCode::service_error,
std::string(operation) + " failed with Win32 error " + std::to_string(error)};
}
}
Result<std::vector<McfgAllocation>> read_system_mcfg() {
const auto required_bytes = GetSystemFirmwareTable(
kAcpiProvider,
kMcfgTable,
nullptr,
0);
if (required_bytes == 0) {
return Result<std::vector<McfgAllocation>>{{firmware_error(
"Read ACPI MCFG table size", GetLastError())}};
}
std::vector<std::uint8_t> table(required_bytes);
const auto returned_bytes = GetSystemFirmwareTable(
kAcpiProvider,
kMcfgTable,
table.data(),
required_bytes);
if (returned_bytes == 0) {
return Result<std::vector<McfgAllocation>>{{firmware_error(
"Read ACPI MCFG table", GetLastError())}};
}
if (returned_bytes > required_bytes) {
return Result<std::vector<McfgAllocation>>{{Error{
ErrorCode::service_error,
"ACPI MCFG table changed size during retrieval; retry the read"}}};
}
table.resize(returned_bytes);
const auto parsed = parse_mcfg_table(table);
if (!parsed.has_value()) {
return Result<std::vector<McfgAllocation>>{{parsed.error()}};
}
return Result<std::vector<McfgAllocation>>{parsed.get()};
}
}
namespace pseries::platform {
namespace {
struct P104GpuLocation {
PciDeviceRecord device;
PciBdf bdf;
std::vector<McfgAllocation> allocations;
};
Result<P104GpuLocation> resolve_p104_gpu_location() {
const auto discovered = enumerate_present_pci_devices();
if (!discovered.has_value()) {
return Result<P104GpuLocation>{{Error{
ErrorCode::hardware_not_found,
"PCI discovery failed: " + discovered.error().message}}};
}
const PciDeviceRecord* gpu = nullptr;
std::size_t gpu_count = 0;
for (const auto& device : discovered.get()) {
if (pseries::is_supported_unlock_gpu(
device.identity.vendor_id, device.identity.device_id)) {
gpu = &device;
++gpu_count;
}
}
if (gpu_count != 1) {
return Result<P104GpuLocation>{{Error{
ErrorCode::hardware_not_found,
"Expected exactly one supported P104-100 or P104-101 GPU"}}};
}
const auto allocations = read_system_mcfg();
if (!allocations.has_value()) {
return Result<P104GpuLocation>{{allocations.error()}};
}
const auto bdf = resolve_mcfg_bdf(allocations.get(), gpu->bus_address);
if (!bdf.has_value()) {
return Result<P104GpuLocation>{{bdf.error()}};
}
return Result<P104GpuLocation>{{P104GpuLocation{
*gpu, bdf.get(), allocations.get()}}};
}
}
Result<PciBdf> resolve_p104_gpu_bdf() {
const auto location = resolve_p104_gpu_location();
if (!location.has_value()) {
return Result<PciBdf>{{location.error()}};
}
return Result<PciBdf>{location.get().bdf};
}
Result<TargetTopology> resolve_p104_target_topology(
const std::wstring& driver_path) {
if (driver_path.empty()) {
return Result<TargetTopology>{{Error{
ErrorCode::invalid_argument,
"A driver path is required to discover PCIe topology"}}};
}
const auto gpu_location = resolve_p104_gpu_location();
if (!gpu_location.has_value()) {
return Result<TargetTopology>{{gpu_location.error()}};
}
const auto& gpu = gpu_location.get().device;
const auto& gpu_bdf = gpu_location.get().bdf;
const auto& allocations = gpu_location.get().allocations;
const auto loaded = SeavoBackend::load(driver_path);
if (!loaded.has_value()) {
return Result<TargetTopology>{{loaded.error()}};
}
const auto& backend = loaded.get();
const auto gpu_link = inspect_pcie_link(
*backend, allocations, gpu_bdf);
if (!gpu_link.has_value()) {
static_cast<void>(backend->close());
return Result<TargetTopology>{{gpu_link.error()}};
}
if (gpu_link.get().vendor_id != gpu.identity.vendor_id ||
gpu_link.get().device_id != gpu.identity.device_id) {
static_cast<void>(backend->close());
return Result<TargetTopology>{{Error{
ErrorCode::hardware_not_found,
"P104 config-space identity does not match Windows PnP"}}};
}
const auto bridge = find_upstream_pcie_bridge(
*backend, allocations, gpu_bdf);
if (!bridge.has_value()) {
static_cast<void>(backend->close());
return Result<TargetTopology>{{bridge.error()}};
}
if (bridge.get().bdf.domain != gpu_bdf.domain) {
static_cast<void>(backend->close());
return Result<TargetTopology>{{Error{
ErrorCode::unsupported,
"P104 and upstream bridge resolved to different PCI segments"}}};
}
const auto upstream_link = inspect_pcie_link(
*backend, allocations, bridge.get().bdf);
if (!upstream_link.has_value()) {
static_cast<void>(backend->close());
return Result<TargetTopology>{{upstream_link.error()}};
}
if (upstream_link.get().vendor_id != bridge.get().vendor_id ||
upstream_link.get().device_id != bridge.get().device_id) {
static_cast<void>(backend->close());
return Result<TargetTopology>{{Error{
ErrorCode::hardware_not_found,
"Upstream bridge identity changed during inspection"}}};
}
const auto cleanup = backend->close();
if (!cleanup.has_value()) {
return Result<TargetTopology>{{cleanup.error()}};
}
TargetTopology target{};
target.gpu = gpu;
target.gpu_bdf = gpu_bdf;
target.upstream_bdf = bridge.get().bdf;
target.gpu_vendor_id = gpu_link.get().vendor_id;
target.gpu_device_id = gpu_link.get().device_id;
target.upstream_vendor_id = upstream_link.get().vendor_id;
target.upstream_device_id = upstream_link.get().device_id;
target.allocations = allocations;
return Result<TargetTopology>{target};
}
}
namespace pseries::platform::detail {
Error declaration_rollback_error(
Error primary,
std::uint32_t previous_value,
const std::function<Result<void>()>& restore,
const std::function<Result<std::uint32_t>()>& readback) {
const auto restored = restore();
if (!restored.has_value()) {
primary.message += "; rollback write failed: ";
primary.message += restored.error().message;
}
const auto observed = readback();
if (!observed.has_value()) {
primary.message += "; rollback readback failed: ";
primary.message += observed.error().message;
} else if (observed.get() != previous_value) {
primary.message += "; rollback verification failed: expected ";
primary.message += std::to_string(previous_value);
primary.message += ", observed ";
primary.message += std::to_string(observed.get());
} else {
primary.message += "; rollback verified";
}
return primary;
}
}
namespace pseries::platform {
namespace {
Result<void> validate_supported_gpu(const P104UnlockRequest& request) {
if (!pseries::is_supported_unlock_gpu(
request.gpu_vendor_id, request.gpu_device_id)) {
return Result<void>{{Error{
ErrorCode::unsupported,
"P2UNLOCK supports P104-100 (10DE:1B87) and "
"P104-101 (10DE:1BC7) only"}}};
}
return Result<void>{};
}
class PnpEnableGuard final {
public:
explicit PnpEnableGuard(std::wstring instance_id)
: instance_id_(std::move(instance_id)) {
}
PnpEnableGuard(const PnpEnableGuard&) = delete;
PnpEnableGuard& operator=(const PnpEnableGuard&) = delete;
~PnpEnableGuard() noexcept {
if (active_) {
try {
const auto enabled = set_pci_device_enabled(instance_id_, true);
if (!enabled.has_value()) {
OutputDebugStringA(
"P2UNLOCK: fallback PnP re-enable failed during transaction cleanup.\n");
}
} catch (...) {
OutputDebugStringA(
"P2UNLOCK: exception during fallback PnP re-enable cleanup.\n");
}
}
}
void arm() noexcept {
active_ = true;
}
void disarm() noexcept {
active_ = false;
}
[[nodiscard]] bool active() const noexcept {
return active_;
}
private:
std::wstring instance_id_;
bool active_{false};
};
Result<std::uint64_t> ensure_parent_directory(const std::wstring& path) {
const auto separator = path.find_last_of(L"\\/");
if (separator == std::wstring::npos || separator == 0) {
return Result<std::uint64_t>{std::uint64_t{0}};
}
const auto parent = path.substr(0, separator);
if (parent.empty()) {
return Result<std::uint64_t>{std::uint64_t{0}};
}
if (CreateDirectoryW(parent.c_str(), nullptr)) {
return Result<std::uint64_t>{std::uint64_t{0}};
}
const auto error = GetLastError();
if (error == ERROR_ALREADY_EXISTS) {
return Result<std::uint64_t>{std::uint64_t{0}};
}
return Result<std::uint64_t>{{win32_error("Create transaction journal directory", error)}};
}
Result<std::uint32_t> read_config(
const SeavoBackend& backend,
std::span<const McfgAllocation> allocations,
const PciBdf& bdf,
std::uint16_t offset,
std::uint8_t width) {
const auto address = pci_ecam_address(allocations, bdf, offset, width);
if (!address.has_value()) {
return Result<std::uint32_t>{{address.error()}};
}
return backend.read_physical(address.get(), width);
}
Result<void> write_config(
const SeavoBackend& backend,
std::span<const McfgAllocation> allocations,
const PciBdf& bdf,
std::uint16_t offset,
std::uint8_t width,
std::uint32_t value) {
const auto address = pci_ecam_address(allocations, bdf, offset, width);
if (!address.has_value()) {
return Result<void>{{address.error()}};
}
return backend.write_physical(address.get(), width, value);
}
Result<std::uint64_t> bar0_physical_address(
std::uint64_t bar0_base,
std::uint32_t offset,
std::uint8_t width) {
if (bar0_base > std::numeric_limits<std::uint64_t>::max() - offset) {
return Result<std::uint64_t>{{Error{
ErrorCode::invalid_argument,
"BAR0 register address overflows physical address space"}}};
}
const auto address = bar0_base + offset;
const auto validation = validate_access(address, width);
if (validation.code != ErrorCode::none) {
return Result<std::uint64_t>{{validation}};
}
if (address > std::numeric_limits<std::uint64_t>::max() -
(static_cast<std::uint64_t>(width) - 1u)) {
return Result<std::uint64_t>{{Error{
ErrorCode::invalid_argument,
"BAR0 register access crosses the physical address limit"}}};
}
return Result<std::uint64_t>{address};
}
Result<std::uint32_t> read_bar0(
const SeavoBackend& backend,
std::uint64_t bar0_base,
std::uint32_t offset,
std::uint8_t width) {
const auto address = bar0_physical_address(bar0_base, offset, width);
if (!address.has_value()) {
return Result<std::uint32_t>{{address.error()}};
}
return backend.read_physical(address.get(), width);
}
Result<void> write_bar0(
const SeavoBackend& backend,
std::uint64_t bar0_base,
std::uint32_t offset,
std::uint8_t width,
std::uint32_t value) {
const auto address = bar0_physical_address(bar0_base, offset, width);
if (!address.has_value()) {
return Result<void>{{address.error()}};
}
return backend.write_physical(address.get(), width, value);
}
Result<std::uint32_t> read_register(
const SeavoBackend& backend,
std::span<const McfgAllocation> allocations,
const PciBdf& gpu_bdf,
const PciBdf& upstream_bdf,
std::uint64_t bar0_base,
const JournalRegisterSnapshot& snapshot) {
switch (snapshot.kind) {
case JournalRegisterKind::gpu_config:
return read_config(backend, allocations, gpu_bdf, static_cast<std::uint16_t>(snapshot.offset), snapshot.width);
case JournalRegisterKind::upstream_config:
return read_config(backend, allocations, upstream_bdf, static_cast<std::uint16_t>(snapshot.offset), snapshot.width);
case JournalRegisterKind::gpu_bar0:
return read_bar0(backend, bar0_base, snapshot.offset, snapshot.width);
}
return Result<std::uint32_t>{{Error{
ErrorCode::invalid_argument,
"Journal contains an unsupported register target"}}};
}
Result<void> write_register(
const SeavoBackend& backend,
std::span<const McfgAllocation> allocations,
const PciBdf& gpu_bdf,
const PciBdf& upstream_bdf,
std::uint64_t bar0_base,
const JournalRegisterSnapshot& snapshot) {
switch (snapshot.kind) {
case JournalRegisterKind::gpu_config:
return write_config(
backend,
allocations,
gpu_bdf,
static_cast<std::uint16_t>(snapshot.offset),
snapshot.width,
snapshot.intended);
case JournalRegisterKind::upstream_config:
return write_config(
backend,
allocations,
upstream_bdf,
static_cast<std::uint16_t>(snapshot.offset),
snapshot.width,
snapshot.intended);
case JournalRegisterKind::gpu_bar0:
return write_bar0(
backend,
bar0_base,
snapshot.offset,
snapshot.width,
snapshot.intended);
}
return Result<void>{{Error{
ErrorCode::invalid_argument,
"Journal contains an unsupported register target"}}};
}
Result<void> apply_and_verify_register(
const SeavoBackend& backend,
std::span<const McfgAllocation> allocations,
const PciBdf& gpu_bdf,
const PciBdf& upstream_bdf,
std::uint64_t bar0_base,
const JournalRegisterSnapshot& snapshot,
std::uint16_t gpu_link_control_2_offset,
std::uint16_t upstream_link_control_2_offset,
bool allow_self_clearing_commit = false) {
const auto written = write_register(
backend, allocations, gpu_bdf, upstream_bdf, bar0_base, snapshot);
if (!written.has_value()) {
return written;
}
const auto observed = read_register(
backend, allocations, gpu_bdf, upstream_bdf, bar0_base, snapshot);
if (!observed.has_value()) {
return Result<void>{{observed.error()}};
}
const auto self_cleared_commit =
allow_self_clearing_commit &&
snapshot.kind == JournalRegisterKind::gpu_bar0 &&
snapshot.offset == 0x8C040 &&
(snapshot.intended & 0x1u) != 0 &&
observed.get() == (snapshot.intended & ~std::uint64_t{1});
const auto transient_bar0_unavailable =
snapshot.kind == JournalRegisterKind::gpu_bar0 &&
snapshot.offset == 0x8C040 &&
observed.get() == 0xFFFFFFFFu &&
pseries::is_p104_link_config_value_legal(snapshot.intended);
const auto deferred_method2_speed_readback =
platform::detail::may_defer_method2_lnkctl2_verification(
snapshot.kind == JournalRegisterKind::gpu_config,
snapshot.kind == JournalRegisterKind::upstream_config,
snapshot.offset,
gpu_link_control_2_offset,
upstream_link_control_2_offset,
snapshot.width,
snapshot.before,
snapshot.intended,
observed.get());
if (observed.get() != snapshot.intended &&
!self_cleared_commit &&
!transient_bar0_unavailable &&
!deferred_method2_speed_readback) {
return Result<void>{{Error{
ErrorCode::service_error,
"Register write verification failed at offset " +
std::to_string(snapshot.offset) + ": before " +
std::to_string(snapshot.before) + ", expected " +
std::to_string(snapshot.intended) + ", observed " +
std::to_string(observed.get())}}};
}
return Result<void>{};
}
template <typename Reader>
Result<void> wait_for_register_settled(
const Reader& read,
const JournalRegisterSnapshot& snapshot,
DWORD interval_ms = 20,
DWORD total_ms = 1000) {
const auto deadline = GetTickCount64() + total_ms;
bool readable = false;
while (GetTickCount64() < deadline) {
const auto current = read(snapshot);
if (current.has_value()) {
readable = true;
const auto self_clearing_commit =
snapshot.kind == JournalRegisterKind::gpu_bar0 &&
snapshot.offset == 0x8C040 &&
(snapshot.intended & 0x1u) != 0 &&
current.get() == (snapshot.intended & ~std::uint32_t{1});
if (current.get() == snapshot.intended || self_clearing_commit) {
return Result<void>{};
}
}
Sleep(interval_ms);
}
return Result<void>{{Error{
ErrorCode::service_error,
(readable ? "Register write did not settle at offset "
: "Register did not become readable after write at offset ") +
std::to_string(snapshot.offset)}}};
}
Result<std::uint64_t> resolve_bar0(
const SeavoBackend& backend,
std::span<const McfgAllocation> allocations,
const PciBdf& gpu_bdf) {
const auto low = read_config(backend, allocations, gpu_bdf, 0x10, 4);
if (!low.has_value()) {
return Result<std::uint64_t>{{low.error()}};
}
if ((low.get() & 0x1u) != 0) {
return Result<std::uint64_t>{{Error{
ErrorCode::unsupported,
"P104 BAR0 is not a memory BAR"}}};
}
std::uint64_t base = low.get() & 0xFFFFFFF0u;
if (((low.get() >> 1) & 0x3u) == 0x2u) {
const auto high = read_config(backend, allocations, gpu_bdf, 0x14, 4);
if (!high.has_value()) {
return Result<std::uint64_t>{{high.error()}};
}
base |= static_cast<std::uint64_t>(high.get()) << 32;
}
if (base == 0) {
return Result<std::uint64_t>{{Error{
ErrorCode::invalid_recovery_state,
"P104 BAR0 is not assigned"}}};
}
return Result<std::uint64_t>{base};
}
Result<std::uint8_t> verify_target_link(
const SeavoBackend& backend,
std::span<const McfgAllocation> allocations,
const PciBdf& gpu_bdf,
const PciBdf& upstream_bdf,
std::uint8_t requested_lanes,
std::uint8_t accepted_lanes,
LinkGeneration target_generation) {
for (unsigned attempt = 0; attempt < 240; ++attempt) {
const auto gpu = inspect_pcie_link(backend, allocations, gpu_bdf);
const auto upstream = inspect_pcie_link(backend, allocations, upstream_bdf);
if (gpu.has_value() && upstream.has_value() &&
gpu.get().link.current_generation == target_generation &&
upstream.get().link.current_generation == target_generation &&
gpu.get().link.negotiated_width.lanes ==
upstream.get().link.negotiated_width.lanes &&
(gpu.get().link.negotiated_width.lanes == requested_lanes ||
gpu.get().link.negotiated_width.lanes == accepted_lanes) &&
gpu.get().link.training_state == LinkTrainingState::stable &&
upstream.get().link.training_state == LinkTrainingState::stable) {
return Result<std::uint8_t>{gpu.get().link.negotiated_width.lanes};
}
Sleep(250);
}
std::string message = std::string("Link did not settle at ") +
(target_generation == LinkGeneration::gen1 ? "Gen1" : "Gen2") +
" x" + std::to_string(requested_lanes);
if (accepted_lanes != requested_lanes) {
message += " or the accepted fallback x" +
std::to_string(accepted_lanes);
}
message += " after the final reload";
return Result<std::uint8_t>{{Error{ErrorCode::unsupported, std::move(message)}}};
}
Result<void> load_ready_backend(
const P104UnlockRequest& request,
std::unique_ptr<SeavoBackend>& backend) {
std::string last_error = "Seavo driver was not loaded";
for (unsigned attempt = 0; attempt < 30; ++attempt) {
auto loaded = SeavoBackend::load(request.driver_path);
if (!loaded.has_value()) {
last_error = loaded.error().message;
Sleep(500);
continue;
}
const auto identity = read_config(
*loaded.get(), request.allocations, request.gpu_bdf, 0x00, 4);
const auto expected_identity =
(static_cast<std::uint32_t>(request.gpu_device_id) << 16) |
static_cast<std::uint32_t>(request.gpu_vendor_id);
if (identity.has_value() && identity.get() == expected_identity) {
backend = std::move(loaded.get());
return Result<void>{};
}
if (!identity.has_value()) {
last_error = identity.error().message;
} else {
last_error = "P104 identity was not readable after PnP enable";
}
static_cast<void>(loaded.get()->close());
Sleep(500);
}
return Result<void>{{Error{
ErrorCode::service_error,
"Timed out waiting for P104 after PnP change: " + last_error}}};
}
bool journal_register_exact_match(
const JournalRegisterSnapshot& snapshot,
std::uint32_t value,
std::uint32_t expected) {
if (value == expected) {
return true;
}
return snapshot.kind == JournalRegisterKind::gpu_bar0 &&
snapshot.offset == 0x8C040 &&
(expected & 0x1u) != 0 &&
value == (expected & ~0x1u);
}
bool journal_register_matches(
const JournalRegisterSnapshot& snapshot,
std::uint32_t value,
std::uint32_t expected) {
return p104_journal_register_matches_transaction_mask(
snapshot, value, expected);
}
bool journal_matches_request_topology(
const P104TransactionJournal& journal,
const P104UnlockRequest& request) noexcept {
return journal.gpu_bdf.domain == request.gpu_bdf.domain &&
journal.gpu_bdf.bus == request.gpu_bdf.bus &&
journal.gpu_bdf.device == request.gpu_bdf.device &&
journal.gpu_bdf.function == request.gpu_bdf.function &&
journal.upstream_bdf.domain == request.upstream_bdf.domain &&
journal.upstream_bdf.bus == request.upstream_bdf.bus &&
journal.upstream_bdf.device == request.upstream_bdf.device &&
journal.upstream_bdf.function == request.upstream_bdf.function &&
journal.gpu_vendor_id == request.gpu_vendor_id &&
journal.gpu_device_id == request.gpu_device_id &&
journal.upstream_vendor_id == request.upstream_vendor_id &&
journal.upstream_device_id == request.upstream_device_id;
}
Result<void> archive_blocked_journal(const std::wstring& path) {
for (unsigned attempt = 0; attempt < 16; ++attempt) {
const auto archive_path =
path + L".blocked." + std::to_wstring(GetTickCount64()) +
L"." + std::to_wstring(attempt) + L".bak";
if (CopyFileW(path.c_str(), archive_path.c_str(), TRUE)) {
OutputDebugStringA(
"P2UNLOCK: Archived blocked transaction journal before Gen2 width rebase.\n");
return Result<void>{};
}
const DWORD error = GetLastError();
if (error != ERROR_FILE_EXISTS && error != ERROR_ALREADY_EXISTS) {
return Result<void>{{win32_error(
"Archive blocked transaction journal", error)}};
}
}
return Result<void>{{Error{
ErrorCode::service_error,
"Could not allocate a unique blocked-journal archive path"}}};
}
bool journal_register_value_known(
const P104TransactionJournal& journal,
JournalRegisterKind kind,
std::uint32_t offset,
std::uint8_t width,
std::uint32_t value) {
return std::any_of(
journal.snapshots.begin(),
journal.snapshots.end(),
[&](const JournalRegisterSnapshot& snapshot) {
return snapshot.kind == kind &&
snapshot.offset == offset &&
snapshot.width == width &&
(journal_register_exact_match(snapshot, value, snapshot.before) ||
journal_register_exact_match(snapshot, value, snapshot.intended));
});
}
struct SimulatedJournalRegister {
JournalRegisterKind kind;
std::uint32_t offset;
std::uint8_t width;
std::uint32_t value;
std::size_t last_matching_snapshot;
};
Result<void> restore_p104_journal(
const P104UnlockRequest& request,
P104TransactionJournal& journal) {
if (journal.phase == P104TransactionPhase::committed ||
journal.phase == P104TransactionPhase::recovered) {
return clear_transaction_journal(request.journal_path);
}
const bool writes_all_applied = !journal.snapshots.empty() &&
std::all_of(
journal.snapshots.begin(),
journal.snapshots.end(),
[](const JournalRegisterSnapshot& snapshot) {
return snapshot.state == JournalWriteState::applied;
});
const bool recovery_phase =
journal.phase == P104TransactionPhase::recovery_required ||
journal.phase == P104TransactionPhase::recovering ||
journal.phase == P104TransactionPhase::blocked;
if (writes_all_applied && !recovery_phase) {
const auto archived = archive_blocked_journal(request.journal_path);
if (!archived.has_value()) {
return archived;
}
OutputDebugStringA(
"P2UNLOCK: Completed transaction journal archived and cleared.\n");
return clear_transaction_journal(request.journal_path);
}
if (!journal_matches_request_topology(journal, request)) {
return Result<void>{{Error{
ErrorCode::invalid_recovery_state,
"The transaction journal belongs to a different PCIe device topology"}}};
}
const auto persist = [&request, &journal] {
return save_transaction_journal(request.journal_path, journal);
};
const auto block_recovery = [&journal, &persist](Error error) {
const auto blocked = advance_transaction_phase(
journal.phase, P104TransactionPhase::blocked);
if (blocked.has_value()) {
journal.phase = blocked.get();
const auto saved = persist();
if (!saved.has_value()) {
error.message += "; could not persist blocked recovery state: ";
error.message += saved.error().message;
}
}
return Result<void>{{std::move(error)}};
};
if (journal.phase != P104TransactionPhase::recovering) {
if (journal.phase != P104TransactionPhase::recovery_required &&
journal.phase != P104TransactionPhase::blocked) {
const auto required = advance_transaction_phase(
journal.phase, P104TransactionPhase::recovery_required);
if (!required.has_value()) {
return Result<void>{{required.error()}};
}
journal.phase = required.get();
const auto saved = persist();
if (!saved.has_value()) {
return saved;
}
}
const auto recovering = advance_transaction_phase(
journal.phase, P104TransactionPhase::recovering);
if (!recovering.has_value()) {
return Result<void>{{recovering.error()}};
}
journal.phase = recovering.get();
const auto saved = persist();
if (!saved.has_value()) {
return saved;
}
}
const auto enabled = set_pci_device_enabled(
request.gpu_instance_id, true);
if (!enabled.has_value()) {
return Result<void>{{enabled.error()}};
}
std::unique_ptr<SeavoBackend> backend;
const auto loaded = load_ready_backend(request, backend);
if (!loaded.has_value()) {
return loaded;
}
const auto close_with_error = [&backend](Error error) {
if (backend) {
const auto closed = backend->close();
backend.reset();
if (!closed.has_value()) {
error.message += "; Seavo cleanup failed: ";
error.message += closed.error().message;
}
}
return Result<void>{{std::move(error)}};
};
const auto gpu_identity = read_config(
*backend, request.allocations, request.gpu_bdf, 0x00, 4);
const auto upstream_identity = read_config(
*backend, request.allocations, request.upstream_bdf, 0x00, 4);
const auto expected_gpu_identity =
(static_cast<std::uint32_t>(request.gpu_device_id) << 16) |
static_cast<std::uint32_t>(request.gpu_vendor_id);
const auto expected_upstream_identity =
(static_cast<std::uint32_t>(request.upstream_device_id) << 16) |
static_cast<std::uint32_t>(request.upstream_vendor_id);
if (!gpu_identity.has_value() || !upstream_identity.has_value() ||
gpu_identity.get() != expected_gpu_identity ||
upstream_identity.get() != expected_upstream_identity) {
return close_with_error(Error{
ErrorCode::hardware_not_found,
"PCIe identity changed during transaction recovery"});
}
const JournalRegisterSnapshot* original_bar0 = nullptr;
for (const auto& snapshot : journal.snapshots) {
if (snapshot.kind != JournalRegisterKind::gpu_config) {
continue;
}
if (snapshot.offset == 0x10 && original_bar0 == nullptr) {
original_bar0 = &snapshot;
}
}
auto bar0 = resolve_bar0(
*backend, request.allocations, request.gpu_bdf);
if (!bar0.has_value()) {
return close_with_error(bar0.error());
}
if (original_bar0 != nullptr) {
const auto current_bar0 = read_config(
*backend, request.allocations, request.gpu_bdf, 0x10, 4);
if (!current_bar0.has_value()) {
return close_with_error(current_bar0.error());
}
if (!journal_register_value_known(
journal, JournalRegisterKind::gpu_config, 0x10, 4,
current_bar0.get())) {
return block_recovery(Error{
ErrorCode::invalid_recovery_state,
"GPU BAR0 mapping no longer matches a value in the transaction journal"});
}
}
std::vector<SimulatedJournalRegister> simulated;
simulated.reserve(journal.snapshots.size());
for (std::size_t reverse = journal.snapshots.size(); reverse > 0; --reverse) {
const auto& snapshot = journal.snapshots[reverse - 1];
if (snapshot.state == JournalWriteState::planned ||
snapshot.state == JournalWriteState::restored ||
snapshot.before == snapshot.intended) {
continue;
}
auto found = std::find_if(
simulated.begin(),
simulated.end(),
[&snapshot](const SimulatedJournalRegister& value) {
return value.kind == snapshot.kind &&
value.offset == snapshot.offset &&
value.width == snapshot.width;
});
if (found == simulated.end()) {
const auto current = read_register(
*backend, request.allocations, request.gpu_bdf,
request.upstream_bdf, bar0.get(), snapshot);
if (!current.has_value()) {
return close_with_error(current.error());
}
auto last_matching_snapshot =
std::numeric_limits<std::size_t>::max();
for (std::size_t candidate_index = 0;
candidate_index < journal.snapshots.size();
++candidate_index) {
const auto& candidate = journal.snapshots[candidate_index];
if (candidate.kind != snapshot.kind ||
candidate.offset != snapshot.offset ||
candidate.width != snapshot.width ||
candidate.state == JournalWriteState::planned ||
candidate.state == JournalWriteState::restored ||
candidate.before == candidate.intended) {
continue;
}
if (journal_register_matches(
candidate, current.get(), candidate.before) ||
journal_register_matches(
candidate, current.get(), candidate.intended)) {
last_matching_snapshot = candidate_index;
}
}
if (last_matching_snapshot ==
std::numeric_limits<std::size_t>::max()) {
return block_recovery(Error{
ErrorCode::invalid_recovery_state,
"Register offset " + std::to_string(snapshot.offset) +
" has value " + std::to_string(current.get()) +
"; no saved transaction stage matches"});
}
simulated.push_back(SimulatedJournalRegister{
snapshot.kind, snapshot.offset, snapshot.width, current.get(),
last_matching_snapshot});
found = std::prev(simulated.end());
}
if (reverse - 1 > found->last_matching_snapshot) {
continue;
}
if (reverse - 1 == found->last_matching_snapshot) {
found->value =
p104_journal_restore_transaction_mask(snapshot, found->value);
continue;
}
if (journal_register_matches(snapshot, found->value, snapshot.before)) {
found->value =
p104_journal_restore_transaction_mask(snapshot, found->value);
continue;
}
if (journal_register_matches(snapshot, found->value, snapshot.intended)) {
found->value =
p104_journal_restore_transaction_mask(snapshot, found->value);
continue;
}
return block_recovery(Error{
ErrorCode::invalid_recovery_state,
"Register offset " + std::to_string(snapshot.offset) +
" has value " + std::to_string(found->value) +
"; expected saved value " + std::to_string(snapshot.before) +
" or transaction value " + std::to_string(snapshot.intended)});
}
for (std::size_t reverse = journal.snapshots.size(); reverse > 0; --reverse) {
auto& snapshot = journal.snapshots[reverse - 1];
if (snapshot.state == JournalWriteState::planned ||
snapshot.state == JournalWriteState::restored) {
continue;
}
if (snapshot.before == snapshot.intended) {
const auto restored = advance_journal_write_state(
snapshot.state, JournalWriteState::restored);
if (!restored.has_value()) {
return close_with_error(restored.error());
}
snapshot.state = restored.get();
const auto saved = persist();
if (!saved.has_value()) {
return close_with_error(saved.error());
}
continue;
}
const auto simulated_register = std::find_if(
simulated.begin(),
simulated.end(),
[&snapshot](const SimulatedJournalRegister& value) {
return value.kind == snapshot.kind &&
value.offset == snapshot.offset &&
value.width == snapshot.width;
});
if (simulated_register == simulated.end()) {
return close_with_error(Error{
ErrorCode::invalid_recovery_state,
"Register was not preflighted for transaction recovery"});
}
if (reverse - 1 > simulated_register->last_matching_snapshot) {
const auto restored = advance_journal_write_state(
snapshot.state, JournalWriteState::restored);
if (!restored.has_value()) {
return close_with_error(restored.error());
}
snapshot.state = restored.get();
const auto saved = persist();
if (!saved.has_value()) {
return close_with_error(saved.error());
}
continue;
}
const auto current = read_register(
*backend, request.allocations, request.gpu_bdf,
request.upstream_bdf, bar0.get(), snapshot);
if (!current.has_value()) {
return close_with_error(current.error());
}
if (!journal_register_matches(snapshot, current.get(), snapshot.before)) {
if (!journal_register_matches(snapshot, current.get(), snapshot.intended)) {
return block_recovery(Error{
ErrorCode::invalid_recovery_state,
"Register offset " + std::to_string(snapshot.offset) +
" changed during transaction recovery"});
}
auto restore = snapshot;
restore.intended =
p104_journal_restore_transaction_mask(snapshot, current.get());
const auto written = write_register(
*backend, request.allocations, request.gpu_bdf,
request.upstream_bdf, bar0.get(), restore);
if (!written.has_value()) {
return close_with_error(written.error());
}
const auto observed = read_register(
*backend, request.allocations, request.gpu_bdf,
request.upstream_bdf, bar0.get(), snapshot);
if (!observed.has_value()) {
return close_with_error(observed.error());
}
if (!journal_register_matches(
snapshot, observed.get(), snapshot.before)) {
return block_recovery(Error{
ErrorCode::service_error,
"Could not verify restoration of PCIe register offset " +
std::to_string(snapshot.offset)});
}
if (snapshot.kind == JournalRegisterKind::gpu_config &&
snapshot.offset == 0x10) {
bar0 = resolve_bar0(
*backend, request.allocations, request.gpu_bdf);
if (!bar0.has_value()) {
return close_with_error(bar0.error());
}
}
}
const auto restored = advance_journal_write_state(
snapshot.state, JournalWriteState::restored);
if (!restored.has_value()) {
return close_with_error(restored.error());
}
snapshot.state = restored.get();
const auto saved = persist();
if (!saved.has_value()) {
return close_with_error(saved.error());
}
}
const auto gpu_link = inspect_pcie_link(
*backend, request.allocations, request.gpu_bdf);
const auto upstream_link = inspect_pcie_link(
*backend, request.allocations, request.upstream_bdf);
if (!gpu_link.has_value() || !upstream_link.has_value() ||
gpu_link.get().link.link_control_offset == 0 ||
upstream_link.get().link.link_control_offset == 0) {
return close_with_error(Error{
ErrorCode::hardware_not_found,
"Could not inspect PCIe Link Control during transaction recovery"});
}
if (p104_journal_allows_safe_gen1_recovery(
journal, gpu_link.get().link, upstream_link.get().link,
request.target_generation == LinkGeneration::gen2)) {
std::vector<JournalRegisterSnapshot> baselines;
baselines.reserve(journal.snapshots.size());
for (const auto& snapshot : journal.snapshots) {
const auto already_recorded = std::find_if(
baselines.begin(),
baselines.end(),
[&snapshot](const JournalRegisterSnapshot& baseline) {
return baseline.kind == snapshot.kind &&
baseline.offset == snapshot.offset &&
baseline.width == snapshot.width;
});
if (already_recorded == baselines.end()) {
baselines.push_back(snapshot);
}
}
for (const auto& baseline : baselines) {
const auto current = read_register(
*backend, request.allocations, request.gpu_bdf,
request.upstream_bdf, bar0.get(), baseline);
if (!current.has_value()) {
return close_with_error(current.error());
}
if (!p104_journal_register_matches_restored_baseline(
baseline, current.get())) {
return block_recovery(Error{
ErrorCode::invalid_recovery_state,
"Safe Gen1 recovery found a register that no longer matches "
"its original value at offset " +
std::to_string(baseline.offset)});
}
}
const auto closed = backend->close();
backend.reset();
if (!closed.has_value()) {
return Result<void>{{closed.error()}};
}
const auto recovered = advance_transaction_phase(
journal.phase, P104TransactionPhase::recovered);
if (!recovered.has_value()) {
return Result<void>{{recovered.error()}};
}
journal.phase = recovered.get();
const auto saved = persist();
if (!saved.has_value()) {
return saved;
}
OutputDebugStringA(
"P2UNLOCK: Transaction registers are restored; accepting stable "
"Gen1 link state after reboot so Method 2 can reapply Gen2.\n");
return clear_transaction_journal(request.journal_path);
}
const auto retrain_link = [&](const PciBdf& bdf,
std::uint16_t offset) -> Result<void> {
const auto control = read_config(
*backend, request.allocations, bdf, offset, 1);
if (!control.has_value()) {
return Result<void>{{control.error()}};
}
return write_config(
*backend, request.allocations, bdf, offset, 1,
control.get() | 0x20u);
};
auto retrained = retrain_link(
request.gpu_bdf, gpu_link.get().link.link_control_offset);
if (retrained.has_value()) {
retrained = retrain_link(
request.upstream_bdf,
upstream_link.get().link.link_control_offset);
}
if (!retrained.has_value()) {
return close_with_error(retrained.error());
}
const auto verified = verify_target_link(
*backend, request.allocations, request.gpu_bdf,
request.upstream_bdf, journal.initial_width.lanes,
journal.initial_width.lanes, journal.initial_generation);
if (!verified.has_value()) {
return block_recovery(verified.error());
}
const auto closed = backend->close();
backend.reset();
if (!closed.has_value()) {
return Result<void>{{closed.error()}};
}
const auto recovered = advance_transaction_phase(
journal.phase, P104TransactionPhase::recovered);
if (!recovered.has_value()) {
return Result<void>{{recovered.error()}};
}
journal.phase = recovered.get();
const auto saved = persist();
if (!saved.has_value()) {
return saved;
}
return clear_transaction_journal(request.journal_path);
}
Result<P104PlanPreview> read_plan(
const SeavoBackend& backend,
const P104UnlockRequest& request) {
const auto supported = validate_supported_gpu(request);
if (!supported.has_value()) {
return Result<P104PlanPreview>{{supported.error()}};
}
const auto gpu_link = inspect_pcie_link(
backend, request.allocations, request.gpu_bdf);
const auto upstream_link = inspect_pcie_link(
backend, request.allocations, request.upstream_bdf);
if (!gpu_link.has_value() || !upstream_link.has_value()) {
return Result<P104PlanPreview>{{Error{
ErrorCode::hardware_not_found,
"Could not read the P104 and upstream PCIe links"}}};
}
if (gpu_link.get().vendor_id != request.gpu_vendor_id ||
gpu_link.get().device_id != request.gpu_device_id ||
upstream_link.get().vendor_id != request.upstream_vendor_id ||
upstream_link.get().device_id != request.upstream_device_id) {
return Result<P104PlanPreview>{{Error{
ErrorCode::hardware_not_found,
"PCIe link identities do not match the discovered GPU/upstream topology"}}};
}
const auto bar0_base = resolve_bar0(
backend, request.allocations, request.gpu_bdf);
if (!bar0_base.has_value()) {
return Result<P104PlanPreview>{{bar0_base.error()}};
}
if (!gpu_link.get().link.maximum_generation.has_value() ||
!upstream_link.get().link.maximum_generation.has_value() ||
*gpu_link.get().link.maximum_generation < LinkGeneration::gen1 ||
*upstream_link.get().link.maximum_generation < LinkGeneration::gen1) {
return Result<P104PlanPreview>{{Error{
ErrorCode::unsupported,
"Both P104 and upstream must advertise Gen1 or better"}}};
}
if (!gpu_link.get().link.maximum_width.has_value() ||
!upstream_link.get().link.maximum_width.has_value()) {
return Result<P104PlanPreview>{{Error{
ErrorCode::unsupported,
"GPU or upstream maximum link width is unavailable"}}};
}
const auto selection = resolve_p104_target_selection(
request.target_lanes,
gpu_link.get().link.maximum_width->lanes,
upstream_link.get().link.maximum_width->lanes);
if (!selection.has_value()) {
return Result<P104PlanPreview>{{selection.error()}};
}
const auto& target = selection.get().request;
const auto accepted_lanes = selection.get().accepted_lanes;
const auto target_generation = request.target_generation;
if (target_generation != LinkGeneration::gen1 &&
target_generation != LinkGeneration::gen2) {
return Result<P104PlanPreview>{{Error{
ErrorCode::unsupported,
"P104 unlock targets Gen1 or Gen2 only"}}};
}
const bool gpu_is_requested =
gpu_link.get().link.current_generation == target_generation &&
gpu_link.get().link.negotiated_width.lanes == target.lanes &&
gpu_link.get().link.training_state == LinkTrainingState::stable;
const bool upstream_is_requested =
upstream_link.get().link.current_generation == target_generation &&
upstream_link.get().link.negotiated_width.lanes == target.lanes &&
upstream_link.get().link.training_state == LinkTrainingState::stable;
const bool gpu_is_accepted =
gpu_link.get().link.current_generation == target_generation &&
gpu_link.get().link.negotiated_width.lanes == accepted_lanes &&
gpu_link.get().link.training_state == LinkTrainingState::stable;
const bool upstream_is_accepted =
upstream_link.get().link.current_generation == target_generation &&
upstream_link.get().link.negotiated_width.lanes == accepted_lanes &&
upstream_link.get().link.training_state == LinkTrainingState::stable;
if ((gpu_is_requested && upstream_is_requested) ||
(gpu_is_accepted && upstream_is_accepted)) {
P104PlanPreview preview{};
preview.gpu_link = gpu_link.get();
preview.upstream_link = upstream_link.get();
preview.bar0_base = bar0_base.get();
preview.target = target;
preview.accepted_lanes = accepted_lanes;
preview.target_generation = target_generation;
preview.width_change_needed = false;
preview.already_target = true;
preview.target_reached = gpu_is_requested && upstream_is_requested;
return Result<P104PlanPreview>{std::move(preview)};
}
const auto baseline_lanes = gpu_link.get().link.negotiated_width.lanes;
const auto baseline_generation = gpu_link.get().link.current_generation;
if ((baseline_generation != LinkGeneration::gen1 &&
baseline_generation != LinkGeneration::gen2) ||
upstream_link.get().link.current_generation != baseline_generation ||
baseline_lanes == 0 ||
upstream_link.get().link.negotiated_width.lanes != baseline_lanes ||
gpu_link.get().link.training_state != LinkTrainingState::stable ||
upstream_link.get().link.training_state != LinkTrainingState::stable) {
return Result<P104PlanPreview>{{Error{
ErrorCode::invalid_recovery_state,
"P104 is neither in a stable Gen1/Gen2 baseline at or below the "
"requested width nor at the requested target"}}};
}
P104InitialRegisters initial{};
const auto upstream_link_control_offset =
upstream_link.get().link.link_control_offset;
const auto upstream_link_control_2_offset =
upstream_link.get().link.link_control_2_offset;
const auto valid_upstream_offset = [](std::uint16_t offset) {
return offset != 0 && offset <= 0xFF && (offset & 0x03u) == 0;
};
if (!valid_upstream_offset(upstream_link_control_offset) ||
!valid_upstream_offset(upstream_link_control_2_offset)) {
return Result<P104PlanPreview>{{Error{
ErrorCode::unsupported,
"Upstream PCIe capability offsets are unavailable"}}};
}
const auto upstream_3e = read_config(
backend, request.allocations, request.upstream_bdf, 0x3E, 2);
const auto upstream_link_control = read_config(
backend,
request.allocations,
request.upstream_bdf,
upstream_link_control_offset,
1);
const auto upstream_link_control_2 = read_config(
backend,
request.allocations,
request.upstream_bdf,
upstream_link_control_2_offset,
1);
const auto gpu_04 = read_config(
backend, request.allocations, request.gpu_bdf, 0x04, 2);
const auto gpu_10 = read_config(
backend, request.allocations, request.gpu_bdf, 0x10, 4);
const auto gpu_a8 = read_config(
backend, request.allocations, request.gpu_bdf, 0xA8, 2);
const auto bar0_88610 = read_bar0(backend, bar0_base.get(), 0x88610, 4);
const auto bar0_8841c = read_bar0(backend, bar0_base.get(), 0x8841C, 4);
const auto bar0_8872c = read_bar0(backend, bar0_base.get(), 0x8872C, 4);
const auto bar0_8c040 = read_bar0(backend, bar0_base.get(), 0x8C040, 4);
if (!upstream_3e.has_value() || !upstream_link_control.has_value() ||
!upstream_link_control_2.has_value() || !gpu_04.has_value() ||
!gpu_10.has_value() || !gpu_a8.has_value() ||
!bar0_88610.has_value() || !bar0_8841c.has_value() ||
!bar0_8872c.has_value() || !bar0_8c040.has_value()) {
return Result<P104PlanPreview>{{Error{
ErrorCode::service_error,
"Could not read all P104 preflight registers"}}};
}
initial.upstream_3e = upstream_3e.get();
initial.upstream_link_control = upstream_link_control.get();
initial.upstream_link_control_2 = upstream_link_control_2.get();
initial.upstream_link_control_offset = upstream_link_control_offset;
initial.upstream_link_control_2_offset = upstream_link_control_2_offset;
initial.gpu_04 = gpu_04.get();
initial.gpu_10 = gpu_10.get();
initial.gpu_a8 = gpu_a8.get();
initial.bar0_88610 = bar0_88610.get();
initial.bar0_8841c = bar0_8841c.get();
initial.bar0_8872c = bar0_8872c.get();
initial.bar0_8c040 = bar0_8c040.get();
const bool width_change_needed = baseline_lanes != target.lanes;
auto plan = build_p104_policy_and_width_plan(
initial, target.lanes, target_generation, width_change_needed);
if (!plan.has_value()) {
return Result<P104PlanPreview>{{plan.error()}};
}
P104PlanPreview preview{};
preview.gpu_link = gpu_link.get();
preview.upstream_link = upstream_link.get();
preview.bar0_base = bar0_base.get();
preview.initial = initial;
preview.target = target;
preview.accepted_lanes = accepted_lanes;
preview.target_generation = target_generation;
preview.width_change_needed = width_change_needed;
preview.policy_and_width = std::move(plan.get());
return Result<P104PlanPreview>{std::move(preview)};
}
Result<void> validate_declaration_request(const P104DeclarationRequest& request) {
if (request.driver_path.empty() || request.allocations.empty()) {
return Result<void>{{Error{
ErrorCode::invalid_argument,
"P104 declaration requires a driver and MCFG map"}}};
}
if (!pseries::is_supported_unlock_gpu(
request.gpu_vendor_id, request.gpu_device_id)) {
return Result<void>{{Error{
ErrorCode::unsupported,
"P2UNLOCK supports P104-100 (10DE:1B87) and "
"P104-101 (10DE:1BC7) only"}}};
}
return Result<void>{};
}
Result<std::unique_ptr<SeavoBackend>> load_declaration_backend(
const P104DeclarationRequest& request) {
auto loaded = SeavoBackend::load(request.driver_path);
if (!loaded.has_value()) {
return Result<std::unique_ptr<SeavoBackend>>{{loaded.error()}};
}
const auto identity = read_config(
*loaded.get(), request.allocations, request.gpu_bdf, 0x00, 4);
const auto expected_identity =
(static_cast<std::uint32_t>(request.gpu_device_id) << 16) |
static_cast<std::uint32_t>(request.gpu_vendor_id);
if (!identity.has_value() || identity.get() != expected_identity) {
const std::string message = identity.has_value()
? "P104 identity changed while loading the declaration backend"
: identity.error().message;
static_cast<void>(loaded.get()->close());
return Result<std::unique_ptr<SeavoBackend>>{{Error{
ErrorCode::hardware_not_found, message}}};
}
return Result<std::unique_ptr<SeavoBackend>>{std::move(loaded.get())};
}
Result<P104DeclarationStatus> read_declaration_status(
const SeavoBackend& backend,
const P104DeclarationRequest& request) {
const auto supported = validate_declaration_request(request);
if (!supported.has_value()) {
return Result<P104DeclarationStatus>{{supported.error()}};
}
const auto gpu_link = inspect_pcie_link(
backend, request.allocations, request.gpu_bdf);
const auto upstream_link = inspect_pcie_link(
backend, request.allocations, request.upstream_bdf);
if (!gpu_link.has_value() || !upstream_link.has_value()) {
return Result<P104DeclarationStatus>{{Error{
ErrorCode::hardware_not_found,
"Could not read the P104 and upstream PCIe links"}}};
}
if (gpu_link.get().vendor_id != request.gpu_vendor_id ||
gpu_link.get().device_id != request.gpu_device_id ||
upstream_link.get().vendor_id != request.upstream_vendor_id ||
upstream_link.get().device_id != request.upstream_device_id) {
return Result<P104DeclarationStatus>{{Error{
ErrorCode::hardware_not_found,
"PCIe identities do not match the discovered GPU/upstream topology"}}};
}
const auto bar0_base = resolve_bar0(
backend, request.allocations, request.gpu_bdf);
if (!bar0_base.has_value()) {
return Result<P104DeclarationStatus>{{bar0_base.error()}};
}
const auto link_config = read_bar0(
backend, bar0_base.get(), kP104LinkConfig0Offset, 4);
if (!link_config.has_value()) {
return Result<P104DeclarationStatus>{{link_config.error()}};
}
P104DeclarationStatus status{};
status.gpu_link = gpu_link.get();
status.upstream_link = upstream_link.get();
status.bar0_base = bar0_base.get();
status.link_config = link_config.get();
status.declared_width = gpu_link.get().link.maximum_width.has_value()
? gpu_link.get().link.maximum_width->lanes
: 0;
status.negotiated_width = gpu_link.get().link.negotiated_width.lanes;
status.stable_link =
(gpu_link.get().link.current_generation == LinkGeneration::gen1 ||
gpu_link.get().link.current_generation == LinkGeneration::gen2) &&
gpu_link.get().link.current_generation ==
upstream_link.get().link.current_generation &&
gpu_link.get().link.training_state == LinkTrainingState::stable &&
upstream_link.get().link.training_state == LinkTrainingState::stable &&
status.negotiated_width != 0 &&
status.negotiated_width ==
upstream_link.get().link.negotiated_width.lanes;
return Result<P104DeclarationStatus>{std::move(status)};
}
Result<void> require_declaration_precondition(
const P104DeclarationStatus& status) {
if (!status.stable_link) {
return Result<void>{{Error{
ErrorCode::invalid_recovery_state,
"Before writing the x16 declaration, the P104 and upstream links "
"must both be stable at the same Gen1 or Gen2 speed"}}};
}
if (status.declared_width == 0) {
return Result<void>{{Error{
ErrorCode::unsupported,
"GPU LNKCAP maximum width is unavailable"}}};
}
return Result<void>{};
}
Result<P104DeclarationStatus> apply_declaration(
const SeavoBackend& backend,
const P104DeclarationRequest& request,
std::uint8_t lanes) {
const auto current = read_declaration_status(backend, request);
if (!current.has_value()) {
return Result<P104DeclarationStatus>{{current.error()}};
}
const auto precondition = require_declaration_precondition(current.get());
if (!precondition.has_value()) {
return Result<P104DeclarationStatus>{{precondition.error()}};
}
const auto intended = build_p104_declaration_value(
current.get().link_config, lanes);
if (!intended.has_value()) {
return Result<P104DeclarationStatus>{{intended.error()}};
}
const auto rollback_failure = [&backend, &current](
Error primary) {
return detail::declaration_rollback_error(
std::move(primary),
current.get().link_config,
[&backend, &current] {
return write_bar0(
backend,
current.get().bar0_base,
kP104LinkConfig0Offset,
4,
current.get().link_config);
},
[&backend, &current] {
return read_bar0(
backend,
current.get().bar0_base,
kP104LinkConfig0Offset,
4);
});
};
if ((current.get().link_config & kP104LinkConfigWidthMask) ==
(intended.get() & kP104LinkConfigWidthMask) &&
current.get().declared_width == lanes) {
return current;
}
if (request.progress) {
const std::string message =
"declaration x" + std::to_string(lanes) +
": writing GPU BAR0 0x8C040 declaration only";
request.progress(message.c_str());
}
const auto written = write_bar0(
backend,
current.get().bar0_base,
kP104LinkConfig0Offset,
4,
intended.get());
if (!written.has_value()) {
return Result<P104DeclarationStatus>{{written.error()}};
}
Sleep(50);
const auto observed = read_bar0(
backend,
current.get().bar0_base,
kP104LinkConfig0Offset,
4);
if (!observed.has_value() || observed.get() != intended.get()) {
Error primary = observed.has_value()
? Error{
ErrorCode::service_error,
"Declaration did not land in GPU BAR0; expected " +
std::to_string(intended.get()) + ", observed " +
std::to_string(observed.get())}
: observed.error();
return Result<P104DeclarationStatus>{{rollback_failure(std::move(primary))}};
}
for (unsigned attempt = 0; attempt < 10; ++attempt) {
const auto gpu_link = inspect_pcie_link(
backend, request.allocations, request.gpu_bdf);
if (gpu_link.has_value() &&
gpu_link.get().link.maximum_width.has_value() &&
gpu_link.get().link.maximum_width->lanes == lanes) {
auto result = current.get();
result.gpu_link = gpu_link.get();
result.declared_width = lanes;
result.link_config = intended.get();
if (request.progress) {
const std::string message =
"declaration x" + std::to_string(lanes) +
": LNKCAP now matches; physical width unchanged";
request.progress(message.c_str());
}
return Result<P104DeclarationStatus>{std::move(result)};
}
Sleep(100);
}
return Result<P104DeclarationStatus>{{rollback_failure(Error{
ErrorCode::unsupported,
"GPU did not report the requested LNKCAP declaration width"})}};
}
}
Result<P104DeclarationStatus> inspect_p104_declaration(
const P104DeclarationRequest& request) {
const auto supported = validate_declaration_request(request);
if (!supported.has_value()) {
return Result<P104DeclarationStatus>{{supported.error()}};
}
auto backend = load_declaration_backend(request);
if (!backend.has_value()) {
return Result<P104DeclarationStatus>{{backend.error()}};
}
const auto status = read_declaration_status(*backend.get(), request);
static_cast<void>(backend.get()->close());
return status;
}
Result<P104DeclarationStatus> execute_p104_declaration(
const P104DeclarationRequest& request,
std::uint8_t lanes) {
P104HardwareWriteGuard writer;
if (!writer.acquired()) {
return Result<P104DeclarationStatus>{{writer.error()}};
}
const auto supported = validate_declaration_request(request);
if (!supported.has_value()) {
return Result<P104DeclarationStatus>{{supported.error()}};
}
auto backend = load_declaration_backend(request);
if (!backend.has_value()) {
return Result<P104DeclarationStatus>{{backend.error()}};
}
const auto result = apply_declaration(*backend.get(), request, lanes);
static_cast<void>(backend.get()->close());
return result;
}
Result<P104DeclarationStatus> execute_p104_decorative_x16(
const P104DeclarationRequest& request) {
P104HardwareWriteGuard writer;
if (!writer.acquired()) {
return Result<P104DeclarationStatus>{{writer.error()}};
}
const auto supported = validate_declaration_request(request);
if (!supported.has_value()) {
return Result<P104DeclarationStatus>{{supported.error()}};
}
auto backend = load_declaration_backend(request);
if (!backend.has_value()) {
return Result<P104DeclarationStatus>{{backend.error()}};
}
const auto result = apply_declaration(*backend.get(), request, 16);
static_cast<void>(backend.get()->close());
return result;
}
Result<P104DeclarationStatus> execute_p104_declaration_negotiated(
const P104DeclarationRequest& request) {
const auto supported = validate_declaration_request(request);
if (!supported.has_value()) {
return Result<P104DeclarationStatus>{{supported.error()}};
}
auto backend = load_declaration_backend(request);
if (!backend.has_value()) {
return Result<P104DeclarationStatus>{{backend.error()}};
}
const auto status = read_declaration_status(*backend.get(), request);
if (!status.has_value()) {
static_cast<void>(backend.get()->close());
return Result<P104DeclarationStatus>{{status.error()}};
}
const auto result = apply_declaration(
*backend.get(), request, status.get().negotiated_width);
static_cast<void>(backend.get()->close());
return result;
}
Result<P104PlanPreview> inspect_p104_plan(const P104UnlockRequest& request) {
if (request.driver_path.empty() ||
request.gpu_instance_id.empty() ||
request.allocations.empty()) {
return Result<P104PlanPreview>{{Error{
ErrorCode::invalid_argument,
"P104 plan requires a driver, instance ID, and MCFG map"}}};
}
std::unique_ptr<SeavoBackend> backend;
const auto loaded = load_ready_backend(request, backend);
if (!loaded.has_value()) {
return Result<P104PlanPreview>{{loaded.error()}};
}
const auto preview = read_plan(*backend, request);
const auto cleanup = backend->close();
if (!preview.has_value()) {
return Result<P104PlanPreview>{{preview.error()}};
}
if (!cleanup.has_value()) {
return Result<P104PlanPreview>{{cleanup.error()}};
}
return preview;
}
Result<void> reconcile_p104_journal(const P104UnlockRequest& request) {
P104HardwareWriteGuard writer;
if (!writer.acquired()) {
return Result<void>{{writer.error()}};
}
if (request.journal_path.empty()) {
return Result<void>{{Error{
ErrorCode::invalid_argument, "P104 reconciliation requires a journal path"}}};
}
const auto attributes = GetFileAttributesW(request.journal_path.c_str());
const auto probe_error = GetLastError();
if (attributes == INVALID_FILE_ATTRIBUTES) {
if (probe_error != ERROR_FILE_NOT_FOUND &&
probe_error != ERROR_PATH_NOT_FOUND) {
return Result<void>{{win32_error("Probe transaction journal", probe_error)}};
}
return Result<void>{};
}
const auto prior = load_transaction_journal(request.journal_path);
if (!prior.has_value()) {
return Result<void>{{Error{
ErrorCode::invalid_recovery_state,
"An unreadable transaction journal exists; recover or remove it "
"before a new unlock"}}};
}
auto journal = prior.get();
if (request.allow_blocked_journal_rebase &&
request.width_only &&
(journal.phase == P104TransactionPhase::blocked ||
journal.phase == P104TransactionPhase::recovery_required) &&
journal_matches_request_topology(journal, request)) {
std::unique_ptr<SeavoBackend> backend;
const auto loaded = load_ready_backend(request, backend);
if (!loaded.has_value()) {
return loaded;
}
const auto gpu = inspect_pcie_link(
*backend, request.allocations, request.gpu_bdf);
const auto upstream = inspect_pcie_link(
*backend, request.allocations, request.upstream_bdf);
if (!gpu.has_value() || !upstream.has_value()) {
const auto closed = backend->close();
auto error = !gpu.has_value() ? gpu.error() : upstream.error();
if (!closed.has_value()) {
error.message += "; Seavo cleanup failed: ";
error.message += closed.error().message;
}
return Result<void>{{std::move(error)}};
}
const bool matching_identity =
gpu.get().vendor_id == request.gpu_vendor_id &&
gpu.get().device_id == request.gpu_device_id &&
upstream.get().vendor_id == request.upstream_vendor_id &&
upstream.get().device_id == request.upstream_device_id;
const bool completed_width =
matching_identity &&
p104_journal_allows_safe_gen1_width_completion(
journal,
gpu.get().link,
upstream.get().link,
request.target_lanes,
request.target_generation == LinkGeneration::gen1);
const bool restart_gen2_width =
matching_identity &&
p104_journal_allows_safe_gen1_width_restart(
journal,
gpu.get().link,
upstream.get().link,
request.target_lanes,
request.allow_blocked_journal_rebase);
const bool completed_gen2_width =
matching_identity &&
p104_journal_allows_safe_gen2_width_completion(
journal,
gpu.get().link,
upstream.get().link,
request.target_lanes,
request.allow_blocked_journal_rebase);
const bool completed_gen2_speed =
matching_identity &&
p104_journal_allows_safe_gen2_speed_completion(
journal,
gpu.get().link,
upstream.get().link);
const bool gen1_speed_reapply =
matching_identity &&
p104_journal_allows_safe_gen1_speed_reapply(
journal,
gpu.get().link,
upstream.get().link,
request.target_lanes);
const auto closed = backend->close();
backend.reset();
if (!closed.has_value()) {
return closed;
}
if (completed_width || restart_gen2_width || completed_gen2_width ||
completed_gen2_speed || gen1_speed_reapply) {
const auto archived = archive_blocked_journal(request.journal_path);
if (!archived.has_value()) {
return archived;
}
return clear_transaction_journal(request.journal_path);
}
}
return restore_p104_journal(request, journal);
}
Result<P104TransactionJournal> execute_p104_unlock(
const P104UnlockRequest& request) {
P104HardwareWriteGuard writer;
if (!writer.acquired()) {
return Result<P104TransactionJournal>{{writer.error()}};
}
if (request.driver_path.empty() ||
request.journal_path.empty() ||
request.gpu_instance_id.empty() ||
request.allocations.empty()) {
return Result<P104TransactionJournal>{{Error{
ErrorCode::invalid_argument,
"P104 unlock requires a driver, journal, instance ID, and MCFG map"}}};
}
const auto supported = validate_supported_gpu(request);
if (!supported.has_value()) {
return Result<P104TransactionJournal>{{supported.error()}};
}
const auto existing_journal =
GetFileAttributesW(request.journal_path.c_str());
const auto journal_probe_error = GetLastError();
std::optional<P104TransactionJournal> blocked_journal;
if (existing_journal != INVALID_FILE_ATTRIBUTES) {
if (request.allow_blocked_journal_rebase) {
const auto prior = load_transaction_journal(request.journal_path);
if (!prior.has_value()) {
return Result<P104TransactionJournal>{{prior.error()}};
}
if (prior.get().phase == P104TransactionPhase::blocked) {
if (!journal_matches_request_topology(prior.get(), request)) {
return Result<P104TransactionJournal>{{Error{
ErrorCode::invalid_recovery_state,
"The blocked transaction journal belongs to a different PCIe topology"}}};
}
blocked_journal = prior.get();
} else {
const auto recovered = reconcile_p104_journal(request);
if (!recovered.has_value()) {
return Result<P104TransactionJournal>{{recovered.error()}};
}
}
} else {
const auto recovered = reconcile_p104_journal(request);
if (!recovered.has_value()) {
return Result<P104TransactionJournal>{{recovered.error()}};
}
}
} else if (journal_probe_error != ERROR_FILE_NOT_FOUND &&
journal_probe_error != ERROR_PATH_NOT_FOUND) {
return Result<P104TransactionJournal>{{win32_error(
"Probe transaction journal", journal_probe_error)}};
}
const auto directory = ensure_parent_directory(request.journal_path);
if (!directory.has_value()) {
return Result<P104TransactionJournal>{{directory.error()}};
}
PnpEnableGuard pnp_guard(request.gpu_instance_id);
std::unique_ptr<SeavoBackend> backend;
const auto initial_load = load_ready_backend(request, backend);
if (!initial_load.has_value()) {
return Result<P104TransactionJournal>{{initial_load.error()}};
}
const auto reload_backend = [&request, &backend]() {
return load_ready_backend(request, backend);
};
const auto preview = read_plan(*backend, request);
if (!preview.has_value()) {
static_cast<void>(backend->close());
return Result<P104TransactionJournal>{{preview.error()}};
}
if (preview.get().already_target) {
static_cast<void>(backend->close());
const auto observed_lanes = preview.get().gpu_link.link.negotiated_width.lanes;
const auto observed_generation = preview.get().gpu_link.link.current_generation;
std::string message = std::string("P104 is already at ") +
(observed_generation == LinkGeneration::gen1 ? "Gen1" : "Gen2") +
" x" + std::to_string(observed_lanes);
if (!preview.get().target_reached) {
message += "; requested x" +
std::to_string(preview.get().target.lanes) +
" was not reached";
}
message += "; no writes were performed";
return Result<P104TransactionJournal>{{Error{
ErrorCode::unsupported, std::move(message)}}};
}
const bool safe_gen2_rebase = blocked_journal.has_value() &&
p104_journal_allows_safe_gen2_width_rebase(
*blocked_journal,
preview.get().gpu_link.link,
preview.get().upstream_link.link,
request.target_lanes,
request.allow_blocked_journal_rebase);
const bool safe_gen1_restart = blocked_journal.has_value() &&
p104_journal_allows_safe_gen1_width_restart(
*blocked_journal,
preview.get().gpu_link.link,
preview.get().upstream_link.link,
request.target_lanes,
request.allow_blocked_journal_rebase);
const bool safe_gen1_speed_reapply = blocked_journal.has_value() &&
p104_journal_allows_safe_gen1_speed_reapply(
*blocked_journal,
preview.get().gpu_link.link,
preview.get().upstream_link.link,
request.target_lanes);
if (blocked_journal.has_value() && !safe_gen1_speed_reapply &&
(!request.width_only || (!safe_gen2_rebase && !safe_gen1_restart))) {
static_cast<void>(backend->close());
return Result<P104TransactionJournal>{{Error{
ErrorCode::invalid_recovery_state,
"A blocked journal can only be rebased for an explicit width change "
"from stable, matched Gen2 links"}}};
}
if (blocked_journal.has_value()) {
const auto archived = archive_blocked_journal(request.journal_path);
if (!archived.has_value()) {
static_cast<void>(backend->close());
return Result<P104TransactionJournal>{{archived.error()}};
}
}
P104TransactionJournal journal{};
journal.transaction_id =
static_cast<std::uint64_t>(GetTickCount64()) ^
(static_cast<std::uint64_t>(GetCurrentProcessId()) << 32);
if (journal.transaction_id == 0) {
journal.transaction_id = 1;
}
journal.gpu_bdf = request.gpu_bdf;
journal.upstream_bdf = request.upstream_bdf;
journal.gpu_vendor_id = request.gpu_vendor_id;
journal.gpu_device_id = request.gpu_device_id;
journal.upstream_vendor_id = request.upstream_vendor_id;
journal.upstream_device_id = request.upstream_device_id;
journal.initial_generation = preview.get().gpu_link.link.current_generation;
journal.initial_width.lanes = preview.get().gpu_link.link.negotiated_width.lanes;
journal.target_generation = preview.get().target_generation;
journal.accepted_width_ceiling.lanes = preview.get().accepted_lanes;
journal.phase = P104TransactionPhase::prepared;
journal.snapshots = preview.get().policy_and_width;
const auto persist = [&request](const P104TransactionJournal& state) {
return save_transaction_journal(request.journal_path, state);
};
const auto set_phase = [&journal, &persist](P104TransactionPhase next) {
const auto advanced = advance_transaction_phase(journal.phase, next);
if (!advanced.has_value()) {
return Result<void>{{advanced.error()}};
}
journal.phase = advanced.get();
return persist(journal);
};
const auto fail_transaction = [&journal, &persist](Error error) {
journal.phase = P104TransactionPhase::recovery_required;
const auto saved = persist(journal);
if (!saved.has_value()) {
error.message += "; failed to persist recovery-required journal: ";
error.message += saved.error().message;
}
return Result<void>{{std::move(error)}};
};
const auto abort_transaction = [&](const Error& error) {
const auto recovery = fail_transaction(error);
auto result_error = recovery.error();
if (backend) {
const auto closed = backend->close();
backend.reset();
if (!closed.has_value()) {
result_error.message += "; Seavo cleanup failed: ";
result_error.message += closed.error().message;
}
}
if (pnp_guard.active()) {
const auto enabled =
set_pci_device_enabled(request.gpu_instance_id, true);
if (enabled.has_value()) {
pnp_guard.disarm();
} else {
result_error.message += "; failed to re-enable P104 after transaction failure: ";
result_error.message += enabled.error().message;
}
}
return Result<P104TransactionJournal>{{std::move(result_error)}};
};
std::uint64_t current_bar0 = preview.get().bar0_base;
auto active_gpu_link_control_2_offset =
preview.get().gpu_link.link.link_control_2_offset;
auto active_upstream_link_control_2_offset =
preview.get().upstream_link.link.link_control_2_offset;
const auto read_current = [&backend, &request, &current_bar0](
const JournalRegisterSnapshot& snapshot) {
return read_register(
*backend,
request.allocations,
request.gpu_bdf,
request.upstream_bdf,
current_bar0,
snapshot);
};
const auto apply_write = [
&backend,
&request,
&current_bar0,
&active_gpu_link_control_2_offset,
&active_upstream_link_control_2_offset](
const JournalRegisterSnapshot& snapshot) {
return apply_and_verify_register(
*backend,
request.allocations,
request.gpu_bdf,
request.upstream_bdf,
current_bar0,
snapshot,
active_gpu_link_control_2_offset,
active_upstream_link_control_2_offset,
true);
};
const auto apply_batch = [&](std::size_t begin, std::size_t end) -> Result<void> {
if (begin >= end || end > journal.snapshots.size()) {
return Result<void>{{Error{
ErrorCode::invalid_argument,
"Journal write batch is outside the prepared register range"}}};
}
for (std::size_t index = begin; index < end; ++index) {
journal.snapshots[index].state = JournalWriteState::pending;
}
const auto marked = persist(journal);
if (!marked.has_value()) {
return fail_transaction(marked.error());
}
for (std::size_t index = begin; index < end; ++index) {
auto& snapshot = journal.snapshots[index];
const auto current = read_current(snapshot);
if (!current.has_value()) {
return fail_transaction(current.error());
}
snapshot.before = current.get();
const auto before_saved = persist(journal);
if (!before_saved.has_value()) {
return fail_transaction(before_saved.error());
}
const auto written = apply_write(snapshot);
if (!written.has_value()) {
return fail_transaction(written.error());
}
snapshot.state = JournalWriteState::applied;
const auto applied_saved = persist(journal);
if (!applied_saved.has_value()) {
return fail_transaction(applied_saved.error());
}
const bool method2_lnkctl2_byte_write =
platform::detail::is_method2_lnkctl2_byte_write(
snapshot.kind == JournalRegisterKind::gpu_config,
snapshot.kind == JournalRegisterKind::upstream_config,
snapshot.offset,
active_gpu_link_control_2_offset,
active_upstream_link_control_2_offset,
snapshot.width);
if (index + 1 < end && !method2_lnkctl2_byte_write) {
const auto settled = wait_for_register_settled(read_current, snapshot);
if (!settled.has_value()) {
return fail_transaction(settled.error());
}
}
}
const auto saved = persist(journal);
if (!saved.has_value()) {
return fail_transaction(saved.error());
}
return Result<void>{};
};
const auto apply_batch_raw = [&](std::size_t begin, std::size_t end) -> Result<void> {
if (begin >= end || end > journal.snapshots.size()) {
return Result<void>{{Error{
ErrorCode::invalid_argument,
"Journal write batch is outside the prepared register range"}}};
}
for (std::size_t index = begin; index < end; ++index) {
journal.snapshots[index].state = JournalWriteState::pending;
}
const auto marked = persist(journal);
if (!marked.has_value()) {
return fail_transaction(marked.error());
}
for (std::size_t index = begin; index < end; ++index) {
auto& snapshot = journal.snapshots[index];
const auto current = read_current(snapshot);
if (!current.has_value()) {
return fail_transaction(current.error());
}
snapshot.before = current.get();
const auto before_saved = persist(journal);
if (!before_saved.has_value()) {
return fail_transaction(before_saved.error());
}
const auto written = write_register(
*backend,
request.allocations,
request.gpu_bdf,
request.upstream_bdf,
current_bar0,
snapshot);
if (!written.has_value()) {
return fail_transaction(written.error());
}
snapshot.state = JournalWriteState::applied;
const auto applied_saved = persist(journal);
if (!applied_saved.has_value()) {
return fail_transaction(applied_saved.error());
}
if (index + 1 < end) {
Sleep(100);
}
}
const auto saved = persist(journal);
if (!saved.has_value()) {
return fail_transaction(saved.error());
}
return Result<void>{};
};
if (blocked_journal.has_value()) {
const auto archived = archive_blocked_journal(request.journal_path);
if (!archived.has_value()) {
static_cast<void>(backend->close());
return Result<P104TransactionJournal>{{archived.error()}};
}
}
const auto prepared = persist(journal);
if (!prepared.has_value()) {
static_cast<void>(backend->close());
return Result<P104TransactionJournal>{{prepared.error()}};
}
if (request.progress) {
request.progress("prepared");
}
const auto policy_phase = set_phase(P104TransactionPhase::policy_armed);
if (!policy_phase.has_value()) {
static_cast<void>(backend->close());
return Result<P104TransactionJournal>{{policy_phase.error()}};
}
const auto policy_write = apply_journaled_write(
journal, 0, persist, read_current, apply_write);
if (!policy_write.has_value()) {
static_cast<void>(backend->close());
return Result<P104TransactionJournal>{{policy_write.error()}};
}
if (request.progress) {
request.progress("policy-armed");
}
const bool has_width_phase = preview.get().width_change_needed;
const bool disable_for_width = has_width_phase && !request.skip_pnp_disable;
if (!has_width_phase) {
if (request.progress) {
request.progress("width-phase-skipped");
}
} else if (!request.skip_pnp_disable) {
const auto disabled =
set_pci_device_enabled(request.gpu_instance_id, false, false);
if (!disabled.has_value()) {
return abort_transaction(disabled.error());
}
pnp_guard.arm();
} else if (request.progress) {
request.progress("pnp-disable-skipped");
}
const auto disabled_phase = set_phase(P104TransactionPhase::gpu_disabled);
if (!disabled_phase.has_value()) {
return abort_transaction(disabled_phase.error());
}
const auto temporary_phase = set_phase(P104TransactionPhase::temporary_access);
if (!temporary_phase.has_value()) {
return abort_transaction(temporary_phase.error());
}
if (has_width_phase) {
const auto width_applied = apply_batch_raw(1, journal.snapshots.size());
if (!width_applied.has_value()) {
return abort_transaction(width_applied.error());
}
}
const auto width_phase = set_phase(P104TransactionPhase::width_configured);
if (!width_phase.has_value()) {
return abort_transaction(width_phase.error());
}
if (has_width_phase) {
Sleep(250);
}
const auto retrained_phase = set_phase(P104TransactionPhase::link_retrained);
if (!retrained_phase.has_value()) {
return abort_transaction(retrained_phase.error());
}
if (request.progress) {
request.progress(has_width_phase ? "width-configured" : "width-phase-skipped");
}
if (has_width_phase && request.skip_pnp_disable) {
const auto restore_start = journal.snapshots.size();
journal.snapshots.push_back(JournalRegisterSnapshot{
JournalRegisterKind::gpu_config,
0x10,
4,
JournalWriteState::planned,
0,
static_cast<std::uint32_t>(current_bar0)});
journal.snapshots.push_back(JournalRegisterSnapshot{
JournalRegisterKind::gpu_config,
0x04,
2,
JournalWriteState::planned,
0,
0x0006});
journal.snapshots.push_back(JournalRegisterSnapshot{
JournalRegisterKind::gpu_bar0,
0x8C040,
4,
JournalWriteState::planned,
0,
preview.get().target.speed_pre_commit});
const auto restore_saved = persist(journal);
if (!restore_saved.has_value()) {
return abort_transaction(restore_saved.error());
}
const auto restored = apply_batch_raw(
restore_start, journal.snapshots.size());
if (!restored.has_value()) {
return abort_transaction(restored.error());
}
if (request.progress) {
request.progress("policy-restored-skip-pnp");
}
}
if (pnp_guard.active()) {
static_cast<void>(backend->close());
backend.reset();
const auto enabled = set_pci_device_enabled(request.gpu_instance_id, true);
if (!enabled.has_value()) {
return abort_transaction(enabled.error());
}
pnp_guard.disarm();
}
const auto enabled_phase = set_phase(P104TransactionPhase::gpu_enabled);
if (!enabled_phase.has_value()) {
return abort_transaction(enabled_phase.error());
}
if (disable_for_width) {
const auto reloaded = reload_backend();
if (!reloaded.has_value()) {
static_cast<void>(fail_transaction(reloaded.error()));
return Result<P104TransactionJournal>{{reloaded.error()}};
}
const auto new_bar0 = resolve_bar0(
*backend, request.allocations, request.gpu_bdf);
if (!new_bar0.has_value()) {
return abort_transaction(new_bar0.error());
}
current_bar0 = new_bar0.get();
}
if (request.width_only) {
const auto verified = verify_target_link(
*backend,
request.allocations,
request.gpu_bdf,
request.upstream_bdf,
preview.get().target.lanes,
preview.get().accepted_lanes,
preview.get().target_generation);
if (!verified.has_value()) {
return abort_transaction(verified.error());
}
const auto verified_phase = set_phase(P104TransactionPhase::verified);
if (!verified_phase.has_value()) {
return abort_transaction(verified_phase.error());
}
const auto committed_phase = set_phase(P104TransactionPhase::committed);
if (!committed_phase.has_value()) {
return abort_transaction(committed_phase.error());
}
if (request.progress) {
const std::string step = std::string("width-only-") +
(preview.get().target_generation == LinkGeneration::gen1
? "gen1x"
: "gen2x") +
std::to_string(verified.get());
request.progress(step.c_str());
}
const auto cleanup = backend->close();
backend.reset();
if (!cleanup.has_value()) {
return Result<P104TransactionJournal>{{cleanup.error()}};
}
return Result<P104TransactionJournal>{std::move(journal)};
}
P104SpeedRegisters speed{};
const auto speed_upstream_link_control_2_offset =
preview.get().upstream_link.link.link_control_2_offset;
if (speed_upstream_link_control_2_offset == 0 ||
speed_upstream_link_control_2_offset > 0xFF ||
(speed_upstream_link_control_2_offset & 0x03u) != 0) {
return abort_transaction(Error{
ErrorCode::unsupported,
"Upstream Link Control 2 offset is unavailable"});
}
const auto speed_upstream_link_control_2 = read_config(
*backend,
request.allocations,
request.upstream_bdf,
speed_upstream_link_control_2_offset,
1);
const auto speed_gpu_link_control_2_offset =
preview.get().gpu_link.link.link_control_2_offset;
if (speed_gpu_link_control_2_offset == 0 ||
speed_gpu_link_control_2_offset > 0xFF ||
(speed_gpu_link_control_2_offset & 0x03u) != 0) {
return abort_transaction(Error{
ErrorCode::unsupported,
"GPU Link Control 2 offset is unavailable"});
}
const auto speed_gpu_link_control_2 = read_config(
*backend,
request.allocations,
request.gpu_bdf,
speed_gpu_link_control_2_offset,
2);
const auto speed_88610 = read_bar0(*backend, current_bar0, 0x88610, 4);
const auto speed_8841c = read_bar0(*backend, current_bar0, 0x8841C, 4);
const auto speed_8872c = read_bar0(*backend, current_bar0, 0x8872C, 4);
const auto speed_8c040 = read_bar0(*backend, current_bar0, 0x8C040, 4);
if (!speed_upstream_link_control_2.has_value() ||
!speed_gpu_link_control_2.has_value() || !speed_88610.has_value() ||
!speed_8841c.has_value() || !speed_8872c.has_value() ||
!speed_8c040.has_value()) {
return abort_transaction(Error{
ErrorCode::service_error,
"Could not read all P104 speed-phase registers"});
}
speed.upstream_link_control_2 = speed_upstream_link_control_2.get();
speed.upstream_link_control_2_offset =
speed_upstream_link_control_2_offset;
speed.gpu_link_control_2_offset =
speed_gpu_link_control_2_offset;
speed.gpu_link_control_2_width =
request.gpu_link_control_2_width;
speed.gpu_link_control_2 = speed_gpu_link_control_2.get();
speed.bar0_88610 = speed_88610.get();
speed.bar0_8841c = speed_8841c.get();
speed.bar0_8872c = speed_8872c.get();
speed.bar0_8c040 = speed_8c040.get();
const auto speed_plan = build_p104_speed_plan(
speed, preview.get().target.lanes, preview.get().target_generation);
if (!speed_plan.has_value()) {
return abort_transaction(speed_plan.error());
}
const auto speed_start = journal.snapshots.size();
journal.snapshots.insert(
journal.snapshots.end(),
speed_plan.get().begin(),
speed_plan.get().end());
const auto speed_saved = persist(journal);
if (!speed_saved.has_value()) {
return abort_transaction(speed_saved.error());
}
const auto speed_applied = apply_batch(speed_start, journal.snapshots.size());
if (!speed_applied.has_value()) {
return abort_transaction(speed_applied.error());
}
const auto speed_phase = set_phase(P104TransactionPhase::speed_configured);
if (!speed_phase.has_value()) {
return abort_transaction(speed_phase.error());
}
if (request.progress) {
request.progress("speed-configured");
}
static_cast<void>(backend->close());
backend.reset();
const auto reload_disabled =
set_pci_device_enabled(request.gpu_instance_id, false, false);
if (!reload_disabled.has_value()) {
return abort_transaction(reload_disabled.error());
}
pnp_guard.arm();
const auto reload_enabled =
set_pci_device_enabled(request.gpu_instance_id, true);
if (!reload_enabled.has_value()) {
return abort_transaction(reload_enabled.error());
}
pnp_guard.disarm();
const auto final_reloaded = reload_backend();
if (!final_reloaded.has_value()) {
return abort_transaction(final_reloaded.error());
}
const auto final_bar0 = resolve_bar0(
*backend, request.allocations, request.gpu_bdf);
if (!final_bar0.has_value()) {
return abort_transaction(final_bar0.error());
}
current_bar0 = final_bar0.get();
const auto final_gpu_link = inspect_pcie_link(
*backend, request.allocations, request.gpu_bdf);
const auto final_upstream_link = inspect_pcie_link(
*backend, request.allocations, request.upstream_bdf);
if (!final_gpu_link.has_value() || !final_upstream_link.has_value()) {
return abort_transaction(!final_gpu_link.has_value()
? final_gpu_link.error()
: final_upstream_link.error());
}
const auto final_upstream_link_control_2_offset =
final_upstream_link.get().link.link_control_2_offset;
if (!valid_upstream_capability_offset(
final_upstream_link_control_2_offset)) {
return abort_transaction(Error{
ErrorCode::unsupported,
"Upstream Link Control 2 offset is unavailable after the final PnP reload"});
}
active_upstream_link_control_2_offset =
final_upstream_link_control_2_offset;
const auto final_gpu_link_control_2_offset =
final_gpu_link.get().link.link_control_2_offset;
if (!valid_link_control_2_offset(final_gpu_link_control_2_offset)) {
return abort_transaction(Error{
ErrorCode::unsupported,
"GPU Link Control 2 offset is unavailable after the final PnP reload"});
}
active_gpu_link_control_2_offset = final_gpu_link_control_2_offset;
const auto final_gpu_link_control_2 = read_config(
*backend,
request.allocations,
request.gpu_bdf,
final_gpu_link_control_2_offset,
request.gpu_link_control_2_width);
if (!final_gpu_link_control_2.has_value()) {
return abort_transaction(final_gpu_link_control_2.error());
}
const auto final_gpu_a8_intended =
preview.get().target_generation == LinkGeneration::gen1
? std::uint32_t{0x0001}
: std::uint32_t{0x0002};
journal.snapshots.push_back(JournalRegisterSnapshot{
JournalRegisterKind::gpu_config,
final_gpu_link_control_2_offset,
request.gpu_link_control_2_width,
JournalWriteState::planned,
final_gpu_link_control_2.get(),
final_gpu_a8_intended});
const auto final_saved = persist(journal);
if (!final_saved.has_value()) {
return abort_transaction(final_saved.error());
}
const auto final_applied =
apply_batch(journal.snapshots.size() - 1, journal.snapshots.size());
if (!final_applied.has_value()) {
return abort_transaction(final_applied.error());
}
const auto verified = verify_target_link(
*backend,
request.allocations,
request.gpu_bdf,
request.upstream_bdf,
preview.get().target.lanes,
preview.get().accepted_lanes,
preview.get().target_generation);
if (!verified.has_value()) {
return abort_transaction(verified.error());
}
const auto verified_phase = set_phase(P104TransactionPhase::verified);
if (!verified_phase.has_value()) {
return abort_transaction(verified_phase.error());
}
const auto committed_phase = set_phase(P104TransactionPhase::committed);
if (!committed_phase.has_value()) {
return abort_transaction(committed_phase.error());
}
if (request.progress) {
const std::string verified_step = std::string("verified-") +
(preview.get().target_generation == LinkGeneration::gen1
? "gen1x"
: "gen2x") +
std::to_string(verified.get());
request.progress(verified_step.c_str());
}
const auto cleanup = backend->close();
backend.reset();
if (!cleanup.has_value()) {
return Result<P104TransactionJournal>{{cleanup.error()}};
}
return Result<P104TransactionJournal>{std::move(journal)};
}
Result<void> hold_p104_gen2(const P104HoldRequest& request) {
auto loaded = SeavoBackend::load(request.driver_path);
if (!loaded.has_value()) {
return Result<void>{{loaded.error()}};
}
auto backend = std::move(loaded.get());
const auto finish = [&backend](Result<void> result) -> Result<void> {
if (backend == nullptr) {
return result;
}
const auto closed = backend->close();
if (!closed.has_value()) {
if (result.has_value()) {
return closed;
}
auto error = result.error();
error.message += "; cleanup failed: ";
error.message += closed.error().message;
return Result<void>{{std::move(error)}};
}
return result;
};
std::uint16_t gpu_lnkctl_offset = 0;
std::uint16_t upstream_lnkctl_offset = 0;
std::uint16_t gpu_lnkctl2_offset = 0;
std::uint16_t upstream_lnkctl2_offset = 0;
std::uint16_t gpu_lnksta_offset = 0;
std::uint16_t upstream_lnksta_offset = 0;
std::uint64_t bar0_base = 0;
const auto refresh_link_status_offsets = [&]() -> Result<void> {
const auto gpu = inspect_pcie_link(
*backend, request.allocations, request.gpu_bdf);
const auto upstream = inspect_pcie_link(
*backend, request.allocations, request.upstream_bdf);
if (!gpu.has_value() || !upstream.has_value()) {
return Result<void>{{!gpu.has_value() ? gpu.error() : upstream.error()}};
}
gpu_lnkctl_offset = gpu.get().link.link_control_offset;
upstream_lnkctl_offset = upstream.get().link.link_control_offset;
gpu_lnkctl2_offset = gpu.get().link.link_control_2_offset;
upstream_lnkctl2_offset = upstream.get().link.link_control_2_offset;
if (gpu_lnkctl_offset == 0 || upstream_lnkctl_offset == 0 ||
gpu_lnkctl2_offset == 0 || upstream_lnkctl2_offset == 0) {
return Result<void>{{Error{
ErrorCode::unsupported,
"Method 2 could not resolve the PCIe Link Control/Status offsets"}}};
}
gpu_lnksta_offset = static_cast<std::uint16_t>(gpu_lnkctl_offset + 0x02u);
upstream_lnksta_offset =
static_cast<std::uint16_t>(upstream_lnkctl_offset + 0x02u);
const auto resolved_bar0 = resolve_bar0(
*backend, request.allocations, request.gpu_bdf);
if (!resolved_bar0.has_value()) {
return Result<void>{{resolved_bar0.error()}};
}
bar0_base = resolved_bar0.get();
return Result<void>{};
};
const auto offsets = refresh_link_status_offsets();
if (!offsets.has_value()) {
return finish(offsets);
}
std::uint16_t sampled_gpu_status = 0;
std::uint16_t sampled_upstream_status = 0;
bool sampled_status_ok = false;
const auto is_stable_gen2_sample = [&]() -> bool {
const auto gpu_status = read_config(
*backend, request.allocations, request.gpu_bdf, gpu_lnksta_offset, 2);
const auto upstream_status = read_config(
*backend, request.allocations, request.upstream_bdf,
upstream_lnksta_offset, 2);
sampled_status_ok =
gpu_status.has_value() && upstream_status.has_value();
if (sampled_status_ok) {
sampled_gpu_status =
static_cast<std::uint16_t>(gpu_status.get());
sampled_upstream_status =
static_cast<std::uint16_t>(upstream_status.get());
}
return sampled_status_ok &&
is_stable_gen2_link_sample(
sampled_gpu_status, sampled_upstream_status);
};
const auto live_write = [&](std::uint32_t offset, std::uint32_t mask,
std::uint32_t value) -> Result<void> {
const auto before = read_bar0(*backend, bar0_base, offset, 4);
if (!before.has_value()) {
return Result<void>{{before.error()}};
}
const std::uint32_t intended = (before.get() & ~mask) | (value & mask);
if (intended == before.get()) {
return Result<void>{};
}
return write_bar0(*backend, bar0_base, offset, 4, intended);
};
const auto apply_live = [&]() -> Result<void> {
auto result = live_write(0x8872C, 0x0000000Fu, 0x00000006u);
if (!result.has_value()) return result;
result = live_write(0x2241C, 0x00000081u, 0x00000081u);
if (!result.has_value()) return result;
result = live_write(0x8841C, 0x00006000u, 0x00000000u);
if (!result.has_value()) return result;
result = live_write(0x8C2C0, 0x00000004u, 0x00000000u);
if (!result.has_value()) return result;
result = live_write(0x8C300, 0x00000010u, 0x00000000u);
if (!result.has_value()) return result;
const auto link_before = read_bar0(*backend, bar0_base, 0x8C040, 4);
if (!link_before.has_value()) {
return Result<void>{{link_before.error()}};
}
const std::uint32_t link_speed =
(link_before.get() & ~0x000C0000u) | 0x00040000u;
if (is_p104_link_config_value_legal(link_speed) &&
link_speed != link_before.get()) {
const auto speed_written =
write_bar0(*backend, bar0_base, 0x8C040, 4, link_speed);
if (!speed_written.has_value()) return speed_written;
}
result = live_write(0x8C1C0, 0x000F0000u, 0x00020000u);
if (!result.has_value()) return result;
result = live_write(0x88610, 0x00001001u, 0x00000001u);
if (!result.has_value()) return result;
return Result<void>{};
};
const auto set_speed = [&]() -> Result<void> {
const auto gpu_control = read_config(
*backend, request.allocations, request.gpu_bdf, gpu_lnkctl2_offset, 1);
if (!gpu_control.has_value()) {
return Result<void>{{gpu_control.error()}};
}
const auto gpu_written = write_config(
*backend, request.allocations, request.gpu_bdf, gpu_lnkctl2_offset, 1,
(gpu_control.get() & ~0x0Fu) | 0x02u);
if (!gpu_written.has_value()) {
return gpu_written;
}
const auto upstream_control = read_config(
*backend, request.allocations, request.upstream_bdf,
upstream_lnkctl2_offset, 1);
if (!upstream_control.has_value()) {
return Result<void>{{upstream_control.error()}};
}
return write_config(
*backend, request.allocations, request.upstream_bdf,
upstream_lnkctl2_offset, 1,
(upstream_control.get() & ~0x0Fu) | 0x02u);
};
const auto retrain = [&]() -> Result<void> {
const auto gpu_control = read_config(
*backend, request.allocations, request.gpu_bdf, gpu_lnkctl_offset, 1);
if (!gpu_control.has_value()) {
return Result<void>{{gpu_control.error()}};
}
const auto gpu_written = write_config(
*backend, request.allocations, request.gpu_bdf, gpu_lnkctl_offset, 1,
gpu_control.get() | 0x20u);
if (!gpu_written.has_value()) {
return gpu_written;
}
const auto upstream_control = read_config(
*backend, request.allocations, request.upstream_bdf,
upstream_lnkctl_offset, 1);
if (!upstream_control.has_value()) {
return Result<void>{{upstream_control.error()}};
}
return write_config(
*backend, request.allocations, request.upstream_bdf,
upstream_lnkctl_offset, 1, upstream_control.get() | 0x20u);
};
const auto recover = [&]() -> Result<void> {
auto result = apply_live();
if (!result.has_value()) return result;
result = set_speed();
if (!result.has_value()) return result;
return retrain();
};
const auto make_sample = [&]() {
return detail::Gen2MonitorSample{
sampled_status_ok,
static_cast<std::uint8_t>(sampled_gpu_status & 0x000Fu),
static_cast<std::uint8_t>(sampled_upstream_status & 0x000Fu),
static_cast<std::uint8_t>((sampled_gpu_status & 0x03F0u) >> 4),
static_cast<std::uint8_t>((sampled_upstream_status & 0x03F0u) >> 4),
(sampled_gpu_status & 0x0800u) != 0,
(sampled_upstream_status & 0x0800u) != 0};
};
constexpr DWORD hold_poll_ms = 20;
constexpr DWORD hold_wait_ms = 20;
const auto start = GetTickCount64();
detail::Gen2Monitor monitor;
std::optional<Error> recovery_error;
const auto protected_recovery = [&]() {
if (request.progress) {
request.progress("method2-reapply-started");
}
if (request.monitor_status) {
const auto status = request.monitor_status(
make_sample(), request.method1_passed
? "reapplying"
: "awaiting_gen2");
if (!status.has_value()) {
recovery_error = status.error();
return false;
}
}
P104HardwareWriteGuard writer(request.stop_requested);
if (!writer.acquired()) {
recovery_error = writer.error();
if (request.monitor_status) {
static_cast<void>(
request.monitor_status(make_sample(), "recovery_failed"));
}
return false;
}
const auto result = recover();
if (!result.has_value()) {
recovery_error = result.error();
if (request.monitor_status) {
static_cast<void>(request.monitor_status(make_sample(), "recovery_failed"));
}
return false;
}
if (request.monitor_status) {
const auto status =
request.monitor_status(make_sample(), "awaiting_gen2");
if (!status.has_value()) {
recovery_error = status.error();
return false;
}
}
return true;
};
const bool monitor_only_start =
request.method1_passed || request.resume_monitor_only;
const auto started = monitor.start(
monitor_only_start, start, protected_recovery);
if (started == detail::Gen2MonitorAction::recovery_failed) {
return finish(Result<void>{{*recovery_error}});
}
if (request.monitor_status) {
const auto status = request.monitor_status(
make_sample(), monitor_only_start
? "monitoring"
: "awaiting_gen2");
if (!status.has_value()) {
return finish(Result<void>{{status.error()}});
}
}
bool gen2_ready_reported = false;
bool worker_ready_reported = false;
const char* method2_log_path = std::getenv("P2UNLOCK_METHOD2_LOG");
std::unique_ptr<std::FILE, int (*)(std::FILE*)> method2_log(
nullptr, &std::fclose);
if (method2_log_path != nullptr && method2_log_path[0] != '\0') {
method2_log.reset(std::fopen(method2_log_path, "a"));
}
const auto log_method2_sample = [&method2_log](
std::uint64_t now_ms, const char* kind,
std::uint16_t gpu_status, std::uint16_t upstream_status,
bool status_ok, bool stable, bool readies,
std::uint64_t recover_total, std::uint64_t recover_fails,
std::uint64_t gap_ms) {
if (!method2_log) {
return;
}
const auto speed = [](std::uint16_t value) {
return static_cast<unsigned>(value & 0x000Fu);
};
const auto width = [](std::uint16_t value) {
return static_cast<unsigned>((value & 0x03F0u) >> 4);
};
const auto training = [](std::uint16_t value) {
return static_cast<unsigned>((value & 0x0800u) != 0);
};
std::fprintf(method2_log.get(),
"%llu %s ok=%d gpu=%u/%u/%u up=%u/%u/%u stable=%d ready=%d "
"recovers=%llu recover_fails=%llu gap_ms=%llu\n",
static_cast<unsigned long long>(now_ms), kind, status_ok ? 1 : 0,
speed(gpu_status), width(gpu_status), training(gpu_status),
speed(upstream_status), width(upstream_status),
training(upstream_status), stable ? 1 : 0, readies ? 1 : 0,
static_cast<unsigned long long>(recover_total),
static_cast<unsigned long long>(recover_fails),
static_cast<unsigned long long>(gap_ms));
};
std::uint64_t recover_count = monitor_only_start ? 0 : 1;
std::uint64_t recover_fail_count = 0;
std::uint64_t last_log_ms = 0;
std::uint64_t last_log_flush_ms = 0;
std::uint64_t last_sample_ms = 0;
std::uint32_t last_signature = 0xFFFFFFFFu;
if (method2_log) {
std::fprintf(method2_log.get(), "=== hold start %llu ===\n",
static_cast<unsigned long long>(start));
std::fflush(method2_log.get());
}
while ((request.duration_ms == 0 ||
GetTickCount64() - start < request.duration_ms) &&
!(request.stop_requested && request.stop_requested())) {
const std::uint64_t now_ms = GetTickCount64();
const bool stable_sample = is_stable_gen2_sample();
const std::uint64_t gap_ms =
last_sample_ms == 0 ? 0 : now_ms - last_sample_ms;
last_sample_ms = now_ms;
const std::uint32_t signature = sampled_status_ok
? (static_cast<std::uint32_t>(sampled_gpu_status) |
(static_cast<std::uint32_t>(sampled_upstream_status) << 16))
: 0xFFFFFFFFu;
if (method2_log &&
(signature != last_signature || now_ms - last_log_ms >= 1000)) {
log_method2_sample(now_ms, "sample", sampled_gpu_status,
sampled_upstream_status, sampled_status_ok, stable_sample,
gen2_ready_reported, recover_count, recover_fail_count, gap_ms);
last_signature = signature;
last_log_ms = now_ms;
if (now_ms - last_log_flush_ms >= 1000) {
std::fflush(method2_log.get());
last_log_flush_ms = now_ms;
}
}
if (request.monitor_status) {
const auto status = request.monitor_status(make_sample(), nullptr);
if (!status.has_value()) {
return finish(Result<void>{{status.error()}});
}
}
if (!worker_ready_reported && request.progress) {
request.progress(monitor.state() == detail::Gen2MonitorState::monitoring
? "method2-monitoring"
: "method2-recovery-awaiting-gen2");
worker_ready_reported = true;
}
const auto action = monitor.observe(
make_sample(), now_ms, protected_recovery);
if (action == detail::Gen2MonitorAction::recovery_started) {
++recover_count;
gen2_ready_reported = false;
if (request.progress) {
request.progress("method2-recovery-awaiting-gen2");
}
if (request.monitor_status) {
const auto status =
request.monitor_status(make_sample(), "reapplying");
if (!status.has_value()) {
return finish(Result<void>{{status.error()}});
}
}
} else if (action == detail::Gen2MonitorAction::recovery_failed) {
++recover_fail_count;
log_method2_sample(now_ms, "recover-failed",
sampled_gpu_status, sampled_upstream_status,
sampled_status_ok, stable_sample, gen2_ready_reported,
recover_count, recover_fail_count, gap_ms);
return finish(Result<void>{{*recovery_error}});
} else if (action == detail::Gen2MonitorAction::recovery_confirmed) {
gen2_ready_reported = true;
if (request.progress) {
request.progress("method2-recovery-success");
request.progress("method2-monitoring");
request.progress("method2-gen2-ready");
}
if (request.monitor_status) {
const auto status =
request.monitor_status(make_sample(), "recovery_success");
if (!status.has_value()) {
return finish(Result<void>{{status.error()}});
}
}
} else if (request.method1_passed && stable_sample &&
!gen2_ready_reported) {
gen2_ready_reported = true;
if (request.progress) {
request.progress("method2-gen2-ready");
}
if (request.monitor_status) {
const auto status =
request.monitor_status(make_sample(), "monitoring");
if (!status.has_value()) {
return finish(Result<void>{{status.error()}});
}
}
}
if (action == detail::Gen2MonitorAction::recovery_started ||
monitor.state() == detail::Gen2MonitorState::awaiting_gen2) {
Sleep(hold_wait_ms);
} else {
Sleep(hold_poll_ms);
}
}
if (method2_log) {
std::fprintf(method2_log.get(),
"=== hold end %llu recovers=%llu recover_fails=%llu ===\n",
static_cast<unsigned long long>(GetTickCount64()),
static_cast<unsigned long long>(recover_count),
static_cast<unsigned long long>(recover_fail_count));
method2_log.reset();
}
return finish(Result<void>{});
}
Result<bool> p104_gen2_stable(const P104HoldRequest& request,
std::uint32_t duration_ms,
std::uint32_t interval_ms) {
auto loaded = SeavoBackend::load(request.driver_path);
if (!loaded.has_value()) {
return Result<bool>{{loaded.error()}};
}
auto& backend = *loaded.get();
const auto gpu_link =
inspect_pcie_link(backend, request.allocations, request.gpu_bdf);
const auto upstream_link =
inspect_pcie_link(backend, request.allocations, request.upstream_bdf);
if (!gpu_link.has_value() || !upstream_link.has_value()) {
Error error{
ErrorCode::service_error,
"Could not inspect the PCIe links for the Gen2 stability probe"};
const auto closed = backend.close();
if (!closed.has_value()) {
error.message += "; cleanup failed: ";
error.message += closed.error().message;
}
return Result<bool>{{std::move(error)}};
}
const auto gpu_lnksta = static_cast<std::uint16_t>(
gpu_link.get().link.link_control_offset + 0x02u);
const auto up_lnksta = static_cast<std::uint16_t>(
upstream_link.get().link.link_control_offset + 0x02u);
if (interval_ms == 0) {
interval_ms = 500;
}
detail::Gen2StabilityWindow stability_window(duration_ms);
bool stable = false;
for (;;) {
const auto g = read_config(backend, request.allocations, request.gpu_bdf,
gpu_lnksta, 2);
const auto u = read_config(backend, request.allocations,
request.upstream_bdf, up_lnksta, 2);
const bool stable_sample = g.has_value() && u.has_value() &&
pseries::is_stable_gen2_link_sample(
static_cast<std::uint16_t>(g.get()),
static_cast<std::uint16_t>(u.get()));
const bool stable_long_enough =
stability_window.observe(stable_sample, GetTickCount64());
if (!stable_sample) {
break;
}
if (stable_long_enough) {
stable = true;
break;
}
Sleep(interval_ms);
}
const auto closed = backend.close();
if (!closed.has_value()) {
return Result<bool>{{closed.error()}};
}
return Result<bool>{stable};
}
}
namespace pseries::platform {
namespace {
std::atomic_uint32_t profile_temporary_file_sequence{0};
Result<void> store_ensure_parent_directory(const std::wstring& path) {
const auto separator = path.find_last_of(L"\\/");
if (separator == std::wstring::npos || separator == 0) {
return Result<void>{{Error{
ErrorCode::invalid_argument,
"The profile path has no parent directory"}}};
}
const auto parent = path.substr(0, separator);
if (CreateDirectoryW(parent.c_str(), nullptr)) {
return Result<void>{};
}
const auto error = GetLastError();
if (error == ERROR_ALREADY_EXISTS) {
return Result<void>{};
}
return Result<void>{{win32_error("Create profile directory", error)}};
}
std::wstring profile_temporary_path(const std::wstring& path) {
return path + L".tmp." +
std::to_wstring(GetCurrentProcessId()) + L"." +
std::to_wstring(profile_temporary_file_sequence.fetch_add(1));
}
Result<void> clean_stale_profile_temporary_files(const std::wstring& path) {
const auto pattern = path + L".tmp.*";
WIN32_FIND_DATAW entry{};
const auto search = FindFirstFileW(pattern.c_str(), &entry);
if (search == INVALID_HANDLE_VALUE) {
const auto error = GetLastError();
if (error == ERROR_FILE_NOT_FOUND || error == ERROR_PATH_NOT_FOUND) {
return Result<void>{};
}
return Result<void>{{win32_error("Find temporary profile files", error)}};
}
const auto now = [] {
FILETIME time{};
GetSystemTimeAsFileTime(&time);
ULARGE_INTEGER value{};
value.LowPart = time.dwLowDateTime;
value.HighPart = time.dwHighDateTime;
return value.QuadPart;
}();
constexpr std::uint64_t stale_after_100ns =
60ull * 60ull * 10000000ull;
Result<void> result{};
do {
if ((entry.dwFileAttributes &
(FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT)) != 0) {
continue;
}
ULARGE_INTEGER modified{};
modified.LowPart = entry.ftLastWriteTime.dwLowDateTime;
modified.HighPart = entry.ftLastWriteTime.dwHighDateTime;
if (now <= modified.QuadPart ||
now - modified.QuadPart <= stale_after_100ns) {
continue;
}
const auto temporary = path.substr(
0, path.find_last_of(L"\\/") + 1) + entry.cFileName;
if (!DeleteFileW(temporary.c_str())) {
const auto error = GetLastError();
if (error != ERROR_FILE_NOT_FOUND) {
result = Result<void>{{win32_error(
"Remove stale temporary profile", error)}};
break;
}
}
} while (FindNextFileW(search, &entry));
const auto find_error = GetLastError();
FindClose(search);
if (!result.has_value()) {
return result;
}
if (find_error != ERROR_NO_MORE_FILES) {
return Result<void>{{win32_error(
"Continue temporary profile search", find_error)}};
}
return Result<void>{};
}
Result<void> clean_stale_profile_temporary_files_once(
const std::wstring& path) {
static std::once_flag cleanup_once;
static std::optional<Error> cleanup_error;
std::call_once(cleanup_once, [&] {
const auto cleaned = clean_stale_profile_temporary_files(path);
if (!cleaned.has_value()) {
cleanup_error = cleaned.error();
}
});
if (cleanup_error.has_value()) {
return Result<void>{{*cleanup_error}};
}
return Result<void>{};
}
Result<void> write_profile_temporary_file(
HANDLE file,
std::string_view contents) {
std::size_t offset = 0;
while (offset < contents.size()) {
const auto chunk = static_cast<DWORD>(std::min<std::size_t>(
contents.size() - offset,
static_cast<std::size_t>(MAXDWORD)));
DWORD written = 0;
if (!WriteFile(file, contents.data() + offset, chunk, &written, nullptr)) {
return Result<void>{{win32_error(
"Write temporary profile", GetLastError())}};
}
if (written == 0) {
return Result<void>{{Error{
ErrorCode::service_error,
"Write temporary profile returned zero bytes"}}};
}
offset += written;
}
if (!FlushFileBuffers(file)) {
return Result<void>{{win32_error(
"Flush temporary profile", GetLastError())}};
}
return Result<void>{};
}
Result<void> write_profile_atomically(
const std::wstring& path,
std::string_view contents) {
for (unsigned attempt = 0; attempt < 16; ++attempt) {
const auto temporary = profile_temporary_path(path);
ScopedFileHandle file;
file.reset(CreateFileW(
temporary.c_str(),
GENERIC_WRITE,
0,
nullptr,
CREATE_NEW,
FILE_ATTRIBUTE_NORMAL | FILE_FLAG_WRITE_THROUGH,
nullptr));
if (file.get() == INVALID_HANDLE_VALUE) {
const auto error = GetLastError();
if (error == ERROR_FILE_EXISTS || error == ERROR_ALREADY_EXISTS) {
continue;
}
return Result<void>{{win32_error(
"Create temporary profile", error)}};
}
const auto write = [&file, &temporary](
const std::wstring& candidate,
std::string_view data) {
if (candidate != temporary) {
return Result<void>{{Error{
ErrorCode::invalid_argument,
"Temporary profile path changed during write"}}};
}
return write_profile_temporary_file(file.get(), data);
};
const auto replace = [&file](
const std::wstring& source,
const std::wstring& destination) {
const auto handle = file.release();
if (handle == INVALID_HANDLE_VALUE || !CloseHandle(handle)) {
return Result<void>{{win32_error(
"Close temporary profile", GetLastError())}};
}
if (!MoveFileExW(
source.c_str(),
destination.c_str(),
MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
return Result<void>{{win32_error(
"Replace profile", GetLastError())}};
}
return Result<void>{};
};
const auto remove = [&file](const std::wstring& candidate) {
std::string failure;
if (file.get() != INVALID_HANDLE_VALUE) {
const auto handle = file.release();
if (!CloseHandle(handle)) {
failure = win32_error("Close temporary profile", GetLastError()).message;
}
}
if (!DeleteFileW(candidate.c_str())) {
const auto error = GetLastError();
if (error != ERROR_FILE_NOT_FOUND) {
if (!failure.empty()) {
failure += "; ";
}
failure += win32_error(
"Remove temporary profile", error).message;
}
}
if (!failure.empty()) {
return Result<void>{{Error{ErrorCode::service_error, failure}}};
}
return Result<void>{};
};
return detail::atomic_replace_file(
path, temporary, contents, write, replace, remove);
}
return Result<void>{{Error{
ErrorCode::service_error,
"Could not allocate a unique temporary profile file"}}};
}
}
std::wstring p104_profile_path() {
wchar_t expanded[MAX_PATH]{};
const auto length = ExpandEnvironmentStringsW(
L"%ProgramData%\\P2UNLOCK\\profile.txt", expanded, MAX_PATH);
if (length == 0 || length > MAX_PATH) {
return L"C:\\ProgramData\\P2UNLOCK\\profile.txt";
}
return std::wstring(expanded, length - 1);
}
struct P104MonitorStatus {
std::uint32_t process_id{};
std::uint64_t process_started_token{};
std::uint64_t updated_ms{};
bool method1_passed{};
std::string event;
detail::Gen2MonitorSample sample{};
};
// This cache is only a same-process fallback for the service while its
// monitor is being paused and restarted. Cross-process readers still require
// the named mapping below.
std::mutex g_p104_monitor_status_local_mutex;
std::optional<P104MonitorStatus> g_p104_monitor_status_local;
constexpr std::uint32_t kP104MonitorStatusMagic = 0x50324D53u;
constexpr std::uint32_t kP104MonitorStatusVersion = 1u;
constexpr std::size_t kP104MonitorStatusEventCapacity = 32;
// Method 2 normally runs in a child process. A C++ global is process-local,
// so the status channel must be an explicitly shared kernel object.
const wchar_t kP104MonitorStatusMappingName[] =
L"Local\\P2UNLOCK.Method2Status";
const wchar_t kP104MonitorStatusMutexName[] =
L"Local\\P2UNLOCK.Method2StatusMutex";
struct P104MonitorStatusShared {
std::uint32_t magic{};
std::uint32_t version{};
std::uint32_t process_id{};
std::uint32_t method1_passed{};
std::uint64_t process_started_token{};
std::uint64_t updated_ms{};
std::uint8_t readable{};
std::uint8_t gpu_speed{};
std::uint8_t upstream_speed{};
std::uint8_t gpu_width{};
std::uint8_t upstream_width{};
std::uint8_t gpu_training{};
std::uint8_t upstream_training{};
char event[kP104MonitorStatusEventCapacity]{};
};
static_assert(sizeof(P104MonitorStatusShared) < 256);
std::uint64_t p104_process_started_token(HANDLE process) {
FILETIME created{};
FILETIME exited{};
FILETIME kernel{};
FILETIME user{};
if (!GetProcessTimes(process, &created, &exited, &kernel, &user)) {
return 0;
}
ULARGE_INTEGER value{};
value.LowPart = created.dwLowDateTime;
value.HighPart = created.dwHighDateTime;
return value.QuadPart;
}
bool p104_monitor_status_is_fresh(
const P104MonitorStatus& status) noexcept {
const auto now = GetTickCount64();
return now >= status.updated_ms &&
now - status.updated_ms <= 5000;
}
class P104MonitorStatusChannel final {
public:
static Result<std::shared_ptr<P104MonitorStatusChannel>> open_writer() {
return open(true);
}
static Result<std::shared_ptr<P104MonitorStatusChannel>> open_reader() {
return open(false);
}
Result<void> save(const P104MonitorStatus& status) {
const DWORD wait = WaitForSingleObject(mutex_, INFINITE);
if (wait != WAIT_OBJECT_0 && wait != WAIT_ABANDONED) {
return Result<void>{{win32_error(
"Lock Method 2 status", wait == WAIT_FAILED
? GetLastError() : ERROR_TIMEOUT)}};
}
P104MonitorStatusShared shared{};
shared.magic = kP104MonitorStatusMagic;
shared.version = kP104MonitorStatusVersion;
shared.process_id = status.process_id;
shared.method1_passed = status.method1_passed ? 1u : 0u;
shared.process_started_token = status.process_started_token;
shared.updated_ms = status.updated_ms;
shared.readable = status.sample.readable ? 1u : 0u;
shared.gpu_speed = status.sample.gpu_speed;
shared.upstream_speed = status.sample.upstream_speed;
shared.gpu_width = status.sample.gpu_width;
shared.upstream_width = status.sample.upstream_width;
shared.gpu_training = status.sample.gpu_training ? 1u : 0u;
shared.upstream_training = status.sample.upstream_training ? 1u : 0u;
const auto event_size = std::min(
status.event.size(), kP104MonitorStatusEventCapacity - 1);
std::memcpy(shared.event, status.event.data(), event_size);
shared.event[event_size] = '\0';
std::memcpy(view_, &shared, sizeof(shared));
if (!ReleaseMutex(mutex_)) {
return Result<void>{{win32_error(
"Unlock Method 2 status", GetLastError())}};
}
return Result<void>{};
}
Result<P104MonitorStatus> load() {
const DWORD wait = WaitForSingleObject(mutex_, INFINITE);
if (wait != WAIT_OBJECT_0 && wait != WAIT_ABANDONED) {
return Result<P104MonitorStatus>{{win32_error(
"Lock Method 2 status", wait == WAIT_FAILED
? GetLastError() : ERROR_TIMEOUT)}};
}
P104MonitorStatusShared shared{};
std::memcpy(&shared, view_, sizeof(shared));
const bool released = ReleaseMutex(mutex_) != FALSE;
if (!released) {
return Result<P104MonitorStatus>{{win32_error(
"Unlock Method 2 status", GetLastError())}};
}
if (shared.magic != kP104MonitorStatusMagic ||
shared.version != kP104MonitorStatusVersion ||
shared.process_id == 0 ||
shared.process_started_token == 0 ||
shared.method1_passed > 1 ||
shared.gpu_speed > 15 || shared.upstream_speed > 15 ||
shared.gpu_width > 63 || shared.upstream_width > 63 ||
shared.gpu_training > 1 || shared.upstream_training > 1 ||
shared.readable > 1) {
return Result<P104MonitorStatus>{{Error{
ErrorCode::invalid_configuration,
"Method 2 shared status is malformed"}}};
}
const auto event_end = std::find(
std::begin(shared.event), std::end(shared.event), '\0');
if (event_end == std::end(shared.event)) {
return Result<P104MonitorStatus>{{Error{
ErrorCode::invalid_configuration,
"Method 2 shared status has an invalid event"}}};
}
P104MonitorStatus status{};
status.process_id = shared.process_id;
status.process_started_token = shared.process_started_token;
status.updated_ms = shared.updated_ms;
status.method1_passed = shared.method1_passed != 0;
status.event.assign(shared.event, event_end);
if (status.event != "monitoring" &&
status.event != "awaiting_gen2" &&
status.event != "reapplying" &&
status.event != "recovery_success" &&
status.event != "recovery_failed") {
return Result<P104MonitorStatus>{{Error{
ErrorCode::invalid_configuration,
"Method 2 shared status has an invalid event"}}};
}
status.sample = detail::Gen2MonitorSample{
shared.readable != 0,
shared.gpu_speed,
shared.upstream_speed,
shared.gpu_width,
shared.upstream_width,
shared.gpu_training != 0,
shared.upstream_training != 0};
return Result<P104MonitorStatus>{std::move(status)};
}
~P104MonitorStatusChannel() {
if (view_ != nullptr) {
UnmapViewOfFile(view_);
}
if (mapping_ != nullptr) {
CloseHandle(mapping_);
}
if (mutex_ != nullptr) {
CloseHandle(mutex_);
}
}
P104MonitorStatusChannel(const P104MonitorStatusChannel&) = delete;
P104MonitorStatusChannel& operator=(
const P104MonitorStatusChannel&) = delete;
private:
P104MonitorStatusChannel(
HANDLE mutex, HANDLE mapping, P104MonitorStatusShared* view)
: mutex_(mutex), mapping_(mapping), view_(view) {
}
static Result<std::shared_ptr<P104MonitorStatusChannel>> open(
bool writer) {
const DWORD mutex_access = SYNCHRONIZE | MUTEX_MODIFY_STATE;
const HANDLE mutex = writer
? CreateMutexW(nullptr, FALSE, kP104MonitorStatusMutexName)
: OpenMutexW(mutex_access, FALSE, kP104MonitorStatusMutexName);
if (mutex == nullptr) {
return Result<std::shared_ptr<P104MonitorStatusChannel>>{{win32_error(
writer ? "Create Method 2 status mutex"
: "Open Method 2 status mutex", GetLastError())}};
}
const HANDLE mapping = writer
? CreateFileMappingW(
INVALID_HANDLE_VALUE, nullptr, PAGE_READWRITE, 0,
static_cast<DWORD>(sizeof(P104MonitorStatusShared)),
kP104MonitorStatusMappingName)
: OpenFileMappingW(
FILE_MAP_READ, FALSE, kP104MonitorStatusMappingName);
if (mapping == nullptr) {
const DWORD error = GetLastError();
CloseHandle(mutex);
return Result<std::shared_ptr<P104MonitorStatusChannel>>{{win32_error(
writer ? "Create Method 2 status mapping"
: "Open Method 2 status mapping", error)}};
}
const DWORD view_access = writer ? FILE_MAP_WRITE : FILE_MAP_READ;
auto* view = static_cast<P104MonitorStatusShared*>(
MapViewOfFile(mapping, view_access, 0, 0,
sizeof(P104MonitorStatusShared)));
if (view == nullptr) {
const DWORD error = GetLastError();
CloseHandle(mapping);
CloseHandle(mutex);
return Result<std::shared_ptr<P104MonitorStatusChannel>>{{win32_error(
"Map Method 2 status", error)}};
}
auto* channel = new (std::nothrow)
P104MonitorStatusChannel(mutex, mapping, view);
if (channel == nullptr) {
UnmapViewOfFile(view);
CloseHandle(mapping);
CloseHandle(mutex);
return Result<std::shared_ptr<P104MonitorStatusChannel>>{{Error{
ErrorCode::service_error,
"Could not allocate the Method 2 status channel"}}};
}
return Result<std::shared_ptr<P104MonitorStatusChannel>>{
std::shared_ptr<P104MonitorStatusChannel>(channel)};
}
HANDLE mutex_{};
HANDLE mapping_{};
P104MonitorStatusShared* view_{};
};
Result<P104MonitorStatus> load_p104_monitor_status() {
const auto channel = P104MonitorStatusChannel::open_reader();
if (!channel.has_value()) {
std::lock_guard<std::mutex> lock(g_p104_monitor_status_local_mutex);
if (g_p104_monitor_status_local.has_value()) {
return Result<P104MonitorStatus>{*g_p104_monitor_status_local};
}
return Result<P104MonitorStatus>{{Error{
ErrorCode::invalid_configuration,
"Method 2 status is not available in shared memory: " +
channel.error().message}}};
}
return channel.get()->load();
}
Result<P104MonitorStatus> active_method2_worker_status(
bool require_fresh_sample = true) {
const auto status = load_p104_monitor_status();
if (!status.has_value()) {
return Result<P104MonitorStatus>{{status.error()}};
}
const HANDLE process = open_method2_worker_process(
status.get().process_id);
if (process == nullptr) {
return Result<P104MonitorStatus>{{win32_error(
"Open background monitor process", GetLastError())}};
}
const DWORD state = WaitForSingleObject(process, 0);
const DWORD wait_error = state == WAIT_FAILED ? GetLastError() : ERROR_SUCCESS;
const DWORD active_process_id = GetProcessId(process);
const std::uint64_t active_process_token =
p104_process_started_token(process);
CloseHandle(process);
if (state != WAIT_TIMEOUT) {
return Result<P104MonitorStatus>{{Error{
ErrorCode::invalid_configuration,
state == WAIT_FAILED
? "Could not verify the background monitor process: Win32 error " +
std::to_string(wait_error)
: "The background monitor process is no longer active"}}};
}
if (!detail::method2_worker_identity_matches(
status.get().process_id,
active_process_id,
status.get().process_started_token,
active_process_token)) {
return Result<P104MonitorStatus>{{Error{
ErrorCode::invalid_configuration,
"The background monitor snapshot belongs to a different process instance"}}};
}
if (require_fresh_sample &&
!p104_monitor_status_is_fresh(status.get())) {
return Result<P104MonitorStatus>{{Error{
ErrorCode::invalid_configuration,
"Background monitor sample is stale; refusing to change worker mode"}}};
}
return Result<P104MonitorStatus>{status.get()};
}
Result<bool> active_method1_passed(bool require_fresh_sample = true) {
const auto status = active_method2_worker_status(require_fresh_sample);
if (!status.has_value()) {
return Result<bool>{{status.error()}};
}
return Result<bool>{status.get().method1_passed};
}
Result<bool> active_method1_monitor_mode() {
const auto status = active_method2_worker_status();
if (!status.has_value()) {
return Result<bool>{{status.error()}};
}
return Result<bool>{detail::method1_monitor_mode_from_status(
status.get().method1_passed, status.get().event)};
}
std::function<Result<void>(
const detail::Gen2MonitorSample&, const char*)>
make_p104_monitor_status_callback(bool method1_passed) {
return [method1_passed, event = std::string(
method1_passed ? "monitoring" : "awaiting_gen2"),
last_write = std::chrono::steady_clock::time_point{},
last_sample = detail::Gen2MonitorSample{},
channel = std::shared_ptr<P104MonitorStatusChannel>{},
channel_error = std::optional<Error>{}](
const detail::Gen2MonitorSample& sample, const char* next_event) mutable {
if (next_event != nullptr) {
event = next_event;
}
const auto now = std::chrono::steady_clock::now();
const bool changed = sample.readable != last_sample.readable ||
sample.gpu_speed != last_sample.gpu_speed ||
sample.upstream_speed != last_sample.upstream_speed ||
sample.gpu_width != last_sample.gpu_width ||
sample.upstream_width != last_sample.upstream_width ||
sample.gpu_training != last_sample.gpu_training ||
sample.upstream_training != last_sample.upstream_training;
if (!changed && next_event == nullptr &&
now - last_write < std::chrono::milliseconds(500)) {
return Result<void>{};
}
P104MonitorStatus status{};
status.process_id = GetCurrentProcessId();
status.process_started_token =
p104_process_started_token(GetCurrentProcess());
status.updated_ms = GetTickCount64();
status.method1_passed = method1_passed;
status.event = event;
status.sample = sample;
if (channel_error.has_value()) {
return Result<void>{{*channel_error}};
}
if (!channel) {
const auto opened = P104MonitorStatusChannel::open_writer();
if (!opened.has_value()) {
channel_error = opened.error();
return Result<void>{{*channel_error}};
}
channel = opened.get();
}
auto saved = channel->save(status);
if (saved.has_value()) {
{
std::lock_guard<std::mutex> lock(g_p104_monitor_status_local_mutex);
g_p104_monitor_status_local = status;
}
last_sample = sample;
last_write = now;
}
return saved;
};
}
std::wstring default_driver_path() {
return std::wstring(kDefaultDriverPath);
}
Result<P104ServiceProfile> load_p104_service_profile() {
const auto path = p104_profile_path();
const auto stale_files = clean_stale_profile_temporary_files_once(path);
if (!stale_files.has_value()) {
return Result<P104ServiceProfile>{{stale_files.error()}};
}
ScopedFileHandle handle;
handle.reset(CreateFileW(
path.c_str(),
GENERIC_READ,
FILE_SHARE_READ | FILE_SHARE_DELETE,
nullptr,
OPEN_EXISTING,
FILE_ATTRIBUTE_NORMAL,
nullptr));
if (handle.get() == INVALID_HANDLE_VALUE) {
const auto error = GetLastError();
if (error == ERROR_FILE_NOT_FOUND || error == ERROR_PATH_NOT_FOUND) {
return Result<P104ServiceProfile>{{Error{
ErrorCode::invalid_configuration,
"No unlock profile is saved"}}};
}
return Result<P104ServiceProfile>{{win32_error("Open profile", error)}};
}
LARGE_INTEGER file_size{};
if (!GetFileSizeEx(handle.get(), &file_size)) {
return Result<P104ServiceProfile>{{win32_error(
"Read profile size", GetLastError())}};
}
if (file_size.QuadPart < 0 ||
static_cast<unsigned long long>(file_size.QuadPart) > 64u * 1024u) {
return Result<P104ServiceProfile>{{Error{
ErrorCode::invalid_configuration,
"Profile file is too large"}}};
}
const auto size = static_cast<std::size_t>(file_size.QuadPart);
std::string text(size, '\0');
std::size_t read_total = 0;
while (read_total < size) {
const auto remaining = size - read_total;
DWORD read = 0;
if (!ReadFile(
handle.get(), text.data() + read_total,
static_cast<DWORD>(remaining), &read, nullptr)) {
return Result<P104ServiceProfile>{{win32_error(
"Read profile", GetLastError())}};
}
if (read == 0) {
return Result<P104ServiceProfile>{{Error{
ErrorCode::invalid_configuration,
"Profile file ended before the expected file size"}}};
}
read_total += read;
}
return parse_p104_service_profile(text);
}
Result<void> save_p104_service_profile(const P104ServiceProfile& profile) {
const auto serialized = serialize_p104_service_profile(profile);
if (!serialized.has_value()) {
return Result<void>{{serialized.error()}};
}
const auto path = p104_profile_path();
const auto directory = store_ensure_parent_directory(path);
if (!directory.has_value()) {
return directory;
}
return write_profile_atomically(path, serialized.get());
}
Result<void> clear_p104_service_profile() {
if (!DeleteFileW(p104_profile_path().c_str())) {
const auto error = GetLastError();
if (error == ERROR_FILE_NOT_FOUND) {
return Result<void>{};
}
return Result<void>{{win32_error("Remove profile", error)}};
}
return Result<void>{};
}
}
namespace pseries::platform {
namespace {
constexpr std::size_t maximum_journal_size = 512;
std::atomic_uint32_t temporary_file_sequence{0};
void store_append_cleanup_error(std::string& message, const char* operation, DWORD error) {
message += "; ";
message += operation;
message += " failed with Win32 error ";
message += std::to_string(error);
}
std::wstring temporary_path_for(const std::wstring& path) {
return path + L".tmp." +
std::to_wstring(GetCurrentProcessId()) + L"." +
std::to_wstring(temporary_file_sequence.fetch_add(1));
}
void close_file(ScopedFileHandle& file, std::string& message) {
const auto handle = file.release();
if (handle == INVALID_HANDLE_VALUE) {
return;
}
if (!CloseHandle(handle)) {
const auto error = GetLastError();
if (message.empty()) {
message = win32_error("Close transaction journal", error).message;
} else {
store_append_cleanup_error(message, "Close transaction journal", error);
}
}
}
}
Result<void> save_transaction_journal(
const std::wstring& path,
const P104TransactionJournal& journal) {
if (path.empty()) {
return Result<void>{{Error{
ErrorCode::invalid_argument,
"Transaction journal path cannot be empty"}}};
}
const auto encoded = serialize_transaction_journal(journal);
if (!encoded.has_value()) {
return Result<void>{{encoded.error()}};
}
if (encoded.get().size() > maximum_journal_size) {
return Result<void>{{Error{
ErrorCode::invalid_recovery_state,
"The encoded transaction journal exceeds the size limit"}}};
}
const auto attributes = GetFileAttributesW(path.c_str());
if (attributes != INVALID_FILE_ATTRIBUTES &&
(attributes & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT)) != 0) {
return Result<void>{{Error{
ErrorCode::invalid_argument,
"Transaction journal destination is not a regular file"}}};
}
if (attributes == INVALID_FILE_ATTRIBUTES) {
const auto error = GetLastError();
if (error != ERROR_FILE_NOT_FOUND && error != ERROR_PATH_NOT_FOUND) {
return Result<void>{{win32_error("Inspect transaction journal destination", error)}};
}
}
std::wstring temporary_path;
ScopedFileHandle file;
for (unsigned attempt = 0; attempt < 16; ++attempt) {
temporary_path = temporary_path_for(path);
file.reset(CreateFileW(
temporary_path.c_str(),
GENERIC_WRITE,
0,
nullptr,
CREATE_NEW,
FILE_ATTRIBUTE_NORMAL | FILE_FLAG_WRITE_THROUGH,
nullptr));
if (file.get() != INVALID_HANDLE_VALUE || GetLastError() != ERROR_FILE_EXISTS) {
break;
}
}
if (file.get() == INVALID_HANDLE_VALUE) {
return Result<void>{{win32_error("Create temporary transaction journal", GetLastError())}};
}
std::string failure;
std::size_t written_total = 0;
while (written_total < encoded.get().size()) {
const auto remaining = encoded.get().size() - written_total;
const auto chunk = static_cast<DWORD>(remaining);
DWORD written = 0;
if (!WriteFile(
file.get(),
encoded.get().data() + written_total,
chunk,
&written,
nullptr)) {
failure = win32_error("Write transaction journal", GetLastError()).message;
break;
}
if (written == 0) {
failure = "Write transaction journal returned zero bytes";
break;
}
written_total += written;
}
if (failure.empty() && !FlushFileBuffers(file.get())) {
failure = win32_error("Flush transaction journal", GetLastError()).message;
}
close_file(file, failure);
if (!failure.empty()) {
if (!DeleteFileW(temporary_path.c_str()) &&
GetLastError() != ERROR_FILE_NOT_FOUND) {
store_append_cleanup_error(failure, "Delete temporary transaction journal", GetLastError());
}
return Result<void>{{Error{ErrorCode::service_error, failure}}};
}
if (!MoveFileExW(
temporary_path.c_str(),
path.c_str(),
MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
const auto error = GetLastError();
std::string message = win32_error("Replace transaction journal", error).message;
if (!DeleteFileW(temporary_path.c_str()) &&
GetLastError() != ERROR_FILE_NOT_FOUND) {
store_append_cleanup_error(message, "Delete temporary transaction journal", GetLastError());
}
return Result<void>{{Error{ErrorCode::service_error, message}}};
}
return Result<void>{};
}
Result<P104TransactionJournal> load_transaction_journal(const std::wstring& path) {
if (path.empty()) {
return Result<P104TransactionJournal>{{Error{
ErrorCode::invalid_argument,
"Transaction journal path cannot be empty"}}};
}
ScopedFileHandle file;
file.reset(CreateFileW(
path.c_str(),
GENERIC_READ,
FILE_SHARE_READ,
nullptr,
OPEN_EXISTING,
FILE_ATTRIBUTE_NORMAL | FILE_FLAG_OPEN_REPARSE_POINT | FILE_FLAG_SEQUENTIAL_SCAN,
nullptr));
if (file.get() == INVALID_HANDLE_VALUE) {
return Result<P104TransactionJournal>{{win32_error(
"Open transaction journal", GetLastError())}};
}
BY_HANDLE_FILE_INFORMATION information{};
if (!GetFileInformationByHandle(file.get(), &information)) {
const auto error = GetLastError();
std::string message = win32_error("Inspect transaction journal", error).message;
close_file(file, message);
return Result<P104TransactionJournal>{{Error{
ErrorCode::service_error, message}}};
}
if ((information.dwFileAttributes &
(FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT)) != 0) {
std::string message = "Transaction journal must be a regular file";
close_file(file, message);
return Result<P104TransactionJournal>{{Error{
ErrorCode::invalid_recovery_state,
message}}};
}
LARGE_INTEGER size{};
if (!GetFileSizeEx(file.get(), &size)) {
const auto error = GetLastError();
std::string message = win32_error("Read transaction journal size", error).message;
close_file(file, message);
return Result<P104TransactionJournal>{{Error{
ErrorCode::service_error,
message}}};
}
if (size.QuadPart < 0 ||
static_cast<unsigned long long>(size.QuadPart) > maximum_journal_size) {
std::string message = "Transaction journal size is out of range";
close_file(file, message);
return Result<P104TransactionJournal>{{Error{
ErrorCode::invalid_recovery_state,
message}}};
}
std::vector<std::uint8_t> bytes(static_cast<std::size_t>(size.QuadPart));
std::size_t read_total = 0;
std::string read_failure;
while (read_total < bytes.size()) {
const auto remaining = bytes.size() - read_total;
DWORD read = 0;
if (!ReadFile(
file.get(),
bytes.data() + read_total,
static_cast<DWORD>(remaining),
&read,
nullptr)) {
read_failure = win32_error("Read transaction journal", GetLastError()).message;
break;
}
if (read == 0) {
read_failure = "Transaction journal ended before the expected file size";
break;
}
read_total += read;
}
close_file(file, read_failure);
if (!read_failure.empty()) {
return Result<P104TransactionJournal>{{Error{
ErrorCode::service_error,
read_failure}}};
}
return parse_transaction_journal(bytes);
}
Result<void> clear_transaction_journal(const std::wstring& path) {
if (path.empty()) {
return Result<void>{{Error{
ErrorCode::invalid_argument,
"Transaction journal path cannot be empty"}}};
}
if (!DeleteFileW(path.c_str())) {
const auto error = GetLastError();
if (error != ERROR_FILE_NOT_FOUND &&
error != ERROR_PATH_NOT_FOUND) {
return Result<void>{{win32_error("Remove transaction journal", error)}};
}
}
return Result<void>{};
}
}
namespace pseries::platform {
namespace {
constexpr DWORD kServiceStopTimeoutMs = 90000;
std::string to_utf8(std::wstring_view value) {
if (value.empty()) {
return {};
}
const int length = WideCharToMultiByte(
CP_UTF8,
0,
value.data(),
static_cast<int>(value.size()),
nullptr,
0,
nullptr,
nullptr);
if (length <= 0) {
return {};
}
std::string result(static_cast<std::size_t>(length), '\0');
const int written = WideCharToMultiByte(
CP_UTF8,
0,
value.data(),
static_cast<int>(value.size()),
result.data(),
length,
nullptr,
nullptr);
if (written <= 0) {
return {};
}
result.resize(static_cast<std::size_t>(written));
return result;
}
std::string win32_error_text(DWORD error) {
std::wstring buffer(512, L'\0');
const DWORD length = FormatMessageW(
FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS,
nullptr,
error,
MAKELANGID(LANG_NEUTRAL, SUBLANG_DEFAULT),
buffer.data(),
static_cast<DWORD>(buffer.size()),
nullptr);
if (length == 0) {
return "Win32 error " + std::to_string(error);
}
std::size_t text_length = static_cast<std::size_t>(length);
while (text_length > 0 &&
(buffer[text_length - 1] == L'\r' || buffer[text_length - 1] == L'\n')) {
--text_length;
}
std::string text = to_utf8(std::wstring_view(buffer.data(), text_length));
if (text.empty()) {
return "Win32 error " + std::to_string(error);
}
return text;
}
Error service_error(const char* operation, DWORD error) {
return Error{
ErrorCode::service_error,
std::string(operation) + " failed: " + win32_error_text(error) +
" (" + std::to_string(error) + ")"};
}
bool wait_for_service_state(SC_HANDLE service, DWORD target, DWORD timeout_ms) {
const auto deadline = GetTickCount64() + timeout_ms;
SERVICE_STATUS status{};
while (GetTickCount64() < deadline) {
if (!QueryServiceStatus(service, &status)) {
return false;
}
if (status.dwCurrentState == target) {
return true;
}
Sleep(100);
}
return false;
}
std::wstring quote_argument(const std::wstring& value) {
std::wstring quoted;
quoted.reserve(value.size() + 2);
quoted.push_back(L'"');
std::size_t backslashes = 0;
for (const wchar_t character : value) {
if (character == L'\\') {
++backslashes;
continue;
}
if (character == L'"') {
quoted.append(backslashes * 2 + 1, L'\\');
quoted.push_back(L'"');
} else {
quoted.append(backslashes, L'\\');
quoted.push_back(character);
}
backslashes = 0;
}
quoted.append(backslashes * 2, L'\\');
quoted.push_back(L'"');
return quoted;
}
std::wstring expanded_path(const wchar_t* expression, const wchar_t* fallback) {
const DWORD length = ExpandEnvironmentStringsW(expression, nullptr, 0);
if (length == 0) {
return fallback;
}
std::wstring result(length, L'\0');
if (ExpandEnvironmentStringsW(expression, result.data(), length) != length) {
return fallback;
}
result.resize(length - 1);
return result;
}
std::wstring program_files_root() {
std::wstring root = expanded_path(L"%ProgramW6432%", L"");
if (root.empty()) {
root = expanded_path(L"%ProgramFiles%", L"");
}
if (root.empty()) {
root = L"C:\\Program Files";
}
return root;
}
Error file_error(const char* operation, const std::error_code& error) {
return Error{
ErrorCode::service_error,
std::string(operation) + " failed: " + error.message()};
}
Result<void> copy_one_file(
const std::filesystem::path& source,
const std::filesystem::path& destination) {
std::error_code ec;
const bool source_exists = std::filesystem::exists(source, ec);
if (ec) {
return Result<void>{{file_error("Inspect install source", ec)}};
}
if (!source_exists) {
return Result<void>{};
}
const bool destination_exists = std::filesystem::exists(destination, ec);
if (ec) {
return Result<void>{{file_error("Inspect install destination", ec)}};
}
if (destination_exists) {
const bool same_file = std::filesystem::equivalent(source, destination, ec);
if (ec) {
return Result<void>{{file_error("Compare install files", ec)}};
}
if (same_file) {
return Result<void>{};
}
}
std::filesystem::create_directories(destination.parent_path(), ec);
if (ec) {
return Result<void>{{file_error("Create install directory", ec)}};
}
ec.clear();
std::filesystem::copy_file(
source,
destination,
std::filesystem::copy_options::overwrite_existing,
ec);
if (ec) {
return Result<void>{{file_error(
("Copy " + source.filename().string()).c_str(), ec)}};
}
return Result<void>{};
}
Result<void> remove_tree(const std::filesystem::path& path) {
std::error_code ec;
const bool path_exists = std::filesystem::exists(path, ec);
if (ec) {
return Result<void>{{file_error(
("Inspect " + path.string()).c_str(), ec)}};
}
if (!path_exists) {
return Result<void>{};
}
std::filesystem::remove_all(path, ec);
if (ec) {
return Result<void>{{file_error(
("Remove " + path.string()).c_str(), ec)}};
}
return Result<void>{};
}
void set_service_description(SC_HANDLE service, const std::wstring& driver_path) {
if (driver_path.empty()) {
return;
}
std::wstring description = driver_path;
SERVICE_DESCRIPTIONW value{};
value.lpDescription = description.data();
ChangeServiceConfig2W(service, SERVICE_CONFIG_DESCRIPTION, &value);
}
}
std::wstring installed_p2unlock_directory() {
return program_files_root() + L"\\P2UNLOCK";
}
std::wstring installed_p2unlock_executable() {
return installed_p2unlock_directory() + L"\\P2UNLOCK.exe";
}
Result<void> install_p2unlock_program_files(const std::wstring& source_exe) {
if (source_exe.empty()) {
return Result<void>{{Error{
ErrorCode::invalid_argument,
"Source executable path must not be empty"}}};
}
const std::filesystem::path source_path(source_exe);
std::error_code ec;
if (!std::filesystem::exists(source_path, ec) || ec) {
return Result<void>{{Error{
ErrorCode::invalid_configuration,
"Source executable not found: " + source_path.string()}}};
}
const auto source_dir = source_path.parent_path();
const auto install_dir = std::filesystem::path(installed_p2unlock_directory());
const auto bundled_driver =
source_dir / L"drivers" / L"SvIoCtrlx64.sys";
ec.clear();
if (!std::filesystem::exists(bundled_driver, ec) || ec) {
return Result<void>{{Error{
ErrorCode::invalid_configuration,
"Bundled Seavo driver not found: " + bundled_driver.string()}}};
}
auto copied = copy_one_file(source_path, install_dir / L"P2UNLOCK.exe");
if (!copied.has_value()) {
return copied;
}
copied = copy_one_file(bundled_driver, install_dir / L"drivers" / L"SvIoCtrlx64.sys");
if (!copied.has_value()) {
return copied;
}
const wchar_t* runtime_dlls[] = {
L"libc++.dll",
L"libunwind.dll",
L"libwinpthread-1.dll",
L"libgcc_s_seh-1.dll",
L"libstdc++-6.dll"};
for (const wchar_t* name : runtime_dlls) {
copied = copy_one_file(source_dir / name, install_dir / name);
if (!copied.has_value()) {
return copied;
}
}
return Result<void>{};
}
Result<void> uninstall_p2unlock_program_files() {
const std::wstring installed_exe = installed_p2unlock_executable();
wchar_t current_path[MAX_PATH]{};
const DWORD current_length = GetModuleFileNameW(nullptr, current_path, MAX_PATH);
std::error_code ec;
const bool running_from_install =
current_length != 0 && current_length < MAX_PATH &&
std::filesystem::equivalent(
std::filesystem::path(std::wstring(current_path, current_length)),
std::filesystem::path(installed_exe),
ec) &&
!ec;
if (running_from_install) {
const auto install_dir = std::filesystem::path(installed_p2unlock_directory());
std::error_code iterator_error;
std::error_code removal_error;
for (std::filesystem::recursive_directory_iterator it(install_dir, iterator_error), end;
it != end && !iterator_error;
it.increment(iterator_error)) {
std::error_code entry_error;
if (!it->is_regular_file(entry_error) || entry_error) {
continue;
}
std::error_code equivalent_error;
if (std::filesystem::equivalent(it->path(), installed_exe, equivalent_error) &&
!equivalent_error) {
continue;
}
std::error_code remove_error;
std::filesystem::remove(it->path(), remove_error);
if (remove_error &&
!MoveFileExW(
it->path().c_str(), nullptr, MOVEFILE_DELAY_UNTIL_REBOOT) &&
!removal_error) {
removal_error = remove_error;
}
}
if (iterator_error) {
return Result<void>{{file_error(
"Enumerate installed files", iterator_error)}};
}
if (removal_error) {
return Result<void>{{file_error(
"Remove installed file", removal_error)}};
}
if (!MoveFileExW(
installed_exe.c_str(),
nullptr,
MOVEFILE_DELAY_UNTIL_REBOOT)) {
return Result<void>{{service_error(
"Schedule installed executable deletion", GetLastError())}};
}
} else {
auto removed = remove_tree(installed_p2unlock_directory());
if (!removed.has_value()) {
return removed;
}
}
const std::wstring program_data =
expanded_path(L"%ProgramData%", L"C:\\ProgramData") + L"\\P2UNLOCK";
return remove_tree(program_data);
}
Result<void> install_p2unlock_service(
const std::wstring& exe_path,
const std::wstring& driver_path) {
if (exe_path.empty()) {
return Result<void>{{Error{
ErrorCode::invalid_argument,
"Service executable path must not be empty"}}};
}
const SC_HANDLE raw_manager = OpenSCManagerW(nullptr, nullptr, SC_MANAGER_ALL_ACCESS);
if (raw_manager == nullptr) {
return Result<void>{{service_error(
"Open service control manager", GetLastError())}};
}
const ScopedServiceHandle manager(raw_manager);
const std::wstring binary_path = quote_argument(exe_path) + L" --service";
const SC_HANDLE raw_service = CreateServiceW(
manager.get(),
kP2UnlockServiceName,
kP2UnlockServiceName,
SERVICE_ALL_ACCESS,
SERVICE_WIN32_OWN_PROCESS,
SERVICE_AUTO_START,
SERVICE_ERROR_NORMAL,
binary_path.c_str(),
nullptr,
nullptr,
nullptr,
nullptr,
nullptr);
if (raw_service != nullptr) {
const ScopedServiceHandle service(raw_service);
set_service_description(service.get(), driver_path);
return Result<void>{};
}
const DWORD create_error = GetLastError();
if (create_error != ERROR_SERVICE_EXISTS) {
return Result<void>{{service_error("Create P2UNLOCK service", create_error)}};
}
const SC_HANDLE raw_existing = OpenServiceW(
manager.get(),
kP2UnlockServiceName,
SERVICE_ALL_ACCESS);
if (raw_existing == nullptr) {
return Result<void>{{service_error(
"Open existing P2UNLOCK service", GetLastError())}};
}
const ScopedServiceHandle service(raw_existing);
if (!ChangeServiceConfigW(
service.get(),
SERVICE_NO_CHANGE,
SERVICE_AUTO_START,
SERVICE_NO_CHANGE,
binary_path.c_str(),
nullptr,
nullptr,
nullptr,
nullptr,
nullptr,
nullptr)) {
return Result<void>{{service_error(
"Configure existing P2UNLOCK service", GetLastError())}};
}
set_service_description(service.get(), driver_path);
return Result<void>{};
}
Result<void> uninstall_p2unlock_service() {
const SC_HANDLE raw_manager = OpenSCManagerW(nullptr, nullptr, SC_MANAGER_ALL_ACCESS);
if (raw_manager == nullptr) {
return Result<void>{{service_error(
"Open service control manager", GetLastError())}};
}
const ScopedServiceHandle manager(raw_manager);
const SC_HANDLE raw_service = OpenServiceW(
manager.get(),
kP2UnlockServiceName,
DELETE);
if (raw_service == nullptr) {
const DWORD error = GetLastError();
if (error == ERROR_SERVICE_DOES_NOT_EXIST) {
return Result<void>{};
}
return Result<void>{{service_error(
"Open P2UNLOCK service for deletion", error)}};
}
const ScopedServiceHandle service(raw_service);
if (!DeleteService(service.get())) {
return Result<void>{{service_error("Delete P2UNLOCK service", GetLastError())}};
}
return Result<void>{};
}
Result<void> start_p2unlock_service() {
const SC_HANDLE raw_manager = OpenSCManagerW(nullptr, nullptr, SC_MANAGER_CONNECT);
if (raw_manager == nullptr) {
return Result<void>{{service_error(
"Open service control manager", GetLastError())}};
}
const ScopedServiceHandle manager(raw_manager);
const SC_HANDLE raw_service = OpenServiceW(
manager.get(),
kP2UnlockServiceName,
SERVICE_START | SERVICE_QUERY_STATUS);
if (raw_service == nullptr) {
const DWORD error = GetLastError();
if (error == ERROR_SERVICE_DOES_NOT_EXIST) {
return Result<void>{{Error{
ErrorCode::service_error,
"P2UNLOCK service is not installed"}}};
}
return Result<void>{{service_error("Open P2UNLOCK service", error)}};
}
const ScopedServiceHandle service(raw_service);
if (!StartServiceW(service.get(), 0, nullptr)) {
const DWORD error = GetLastError();
if (error == ERROR_SERVICE_ALREADY_RUNNING) {
return Result<void>{};
}
return Result<void>{{service_error("Start P2UNLOCK service", error)}};
}
if (!wait_for_service_state(service.get(), SERVICE_RUNNING, 10000)) {
return Result<void>{{service_error(
"Wait for P2UNLOCK service start", ERROR_SERVICE_REQUEST_TIMEOUT)}};
}
return Result<void>{};
}
Result<void> stop_p2unlock_service() {
const SC_HANDLE raw_manager = OpenSCManagerW(nullptr, nullptr, SC_MANAGER_CONNECT);
if (raw_manager == nullptr) {
return Result<void>{{service_error(
"Open service control manager", GetLastError())}};
}
const ScopedServiceHandle manager(raw_manager);
const SC_HANDLE raw_service = OpenServiceW(
manager.get(), kP2UnlockServiceName,
SERVICE_STOP | SERVICE_QUERY_STATUS);
if (raw_service == nullptr) {
const DWORD error = GetLastError();
if (error == ERROR_SERVICE_DOES_NOT_EXIST) {
return Result<void>{};
}
return Result<void>{{service_error("Open P2UNLOCK service", error)}};
}
const ScopedServiceHandle service(raw_service);
const ULONGLONG deadline = GetTickCount64() + kServiceStopTimeoutMs;
while (GetTickCount64() < deadline) {
SERVICE_STATUS current{};
if (!QueryServiceStatus(service.get(), &current)) {
return Result<void>{{service_error(
"Query P2UNLOCK service before stop", GetLastError())}};
}
if (current.dwCurrentState == SERVICE_STOPPED) {
return Result<void>{};
}
if (current.dwCurrentState == SERVICE_STOP_PENDING) {
break;
}
if (current.dwCurrentState != SERVICE_RUNNING &&
current.dwCurrentState != SERVICE_PAUSED) {
Sleep(100);
continue;
}
SERVICE_STATUS requested{};
if (ControlService(service.get(), SERVICE_CONTROL_STOP, &requested)) {
break;
}
const DWORD error = GetLastError();
if (error == ERROR_SERVICE_NOT_ACTIVE ||
error == ERROR_SERVICE_CANNOT_ACCEPT_CTRL) {
Sleep(100);
continue;
}
return Result<void>{{service_error("Stop P2UNLOCK service", error)}};
}
while (true) {
SERVICE_STATUS current{};
if (!QueryServiceStatus(service.get(), &current)) {
return Result<void>{{service_error(
"Query P2UNLOCK service while stopping", GetLastError())}};
}
if (current.dwCurrentState == SERVICE_STOPPED) {
return Result<void>{};
}
if (GetTickCount64() >= deadline) {
return Result<void>{{service_error(
"Wait for P2UNLOCK service stop", ERROR_SERVICE_REQUEST_TIMEOUT)}};
}
Sleep(100);
}
}
Result<bool> p2unlock_service_is_active() {
const SC_HANDLE raw_manager =
OpenSCManagerW(nullptr, nullptr, SC_MANAGER_CONNECT);
if (raw_manager == nullptr) {
return Result<bool>{{service_error(
"Open service control manager", GetLastError())}};
}
const ScopedServiceHandle manager(raw_manager);
const SC_HANDLE raw_service = OpenServiceW(
manager.get(),
kP2UnlockServiceName,
SERVICE_QUERY_STATUS);
if (raw_service == nullptr) {
const DWORD error = GetLastError();
if (error == ERROR_SERVICE_DOES_NOT_EXIST) {
return Result<bool>{false};
}
return Result<bool>{{service_error(
"Open P2UNLOCK service status", error)}};
}
const ScopedServiceHandle service(raw_service);
SERVICE_STATUS status{};
if (!QueryServiceStatus(service.get(), &status)) {
return Result<bool>{{service_error(
"Query P2UNLOCK service status", GetLastError())}};
}
return Result<bool>{status.dwCurrentState != SERVICE_STOPPED};
}
}
namespace pseries::platform {
namespace {
constexpr wchar_t kPipeName[] = L"\\\\.\\pipe\\P2UNLOCK";
constexpr DWORD kPipeBufferSize = 4096;
constexpr std::size_t kBufferSize = 4096;
constexpr std::size_t kMaximumServiceMessageBytes = 64u * 1024u;
#ifndef PIPE_REJECT_REMOTE_CLIENTS
#define PIPE_REJECT_REMOTE_CLIENTS 0x00000008
#endif
constexpr DWORD kPipeAceCapacity = static_cast<DWORD>(
sizeof(ACCESS_ALLOWED_ACE) - sizeof(DWORD) + SECURITY_MAX_SID_SIZE);
constexpr DWORD kPipeAclCapacity = static_cast<DWORD>(sizeof(ACL)) +
2 * kPipeAceCapacity;
struct PipeSecurity {
SECURITY_DESCRIPTOR descriptor{};
alignas(ACL) BYTE acl_storage[kPipeAclCapacity]{};
BYTE system_sid[SECURITY_MAX_SID_SIZE]{};
BYTE administrators_sid[SECURITY_MAX_SID_SIZE]{};
};
static_assert(kPipeAclCapacity >= static_cast<DWORD>(sizeof(ACL)));
static_assert(sizeof(PipeSecurity::acl_storage) ==
static_cast<std::size_t>(kPipeAclCapacity));
static_assert(alignof(PipeSecurity) >= alignof(ACL));
ACL* pipe_acl(PipeSecurity& security) noexcept {
return reinterpret_cast<ACL*>(security.acl_storage);
}
class ScopedHandle final {
public:
explicit ScopedHandle(
HANDLE value = INVALID_HANDLE_VALUE,
HANDLE invalid_value = INVALID_HANDLE_VALUE) noexcept
: value_(value), invalid_value_(invalid_value) {
}
ScopedHandle(const ScopedHandle&) = delete;
ScopedHandle& operator=(const ScopedHandle&) = delete;
~ScopedHandle() {
if (value_ != invalid_value_) {
CloseHandle(value_);
}
}
[[nodiscard]] bool valid() const noexcept {
return value_ != invalid_value_;
}
[[nodiscard]] HANDLE get() const noexcept {
return value_;
}
[[nodiscard]] HANDLE release() noexcept {
const auto value = value_;
value_ = invalid_value_;
return value;
}
private:
HANDLE value_;
HANDLE invalid_value_;
};
enum class IoResult {
completed,
stopped,
disconnected,
failed,
};
bool is_client_disconnect(DWORD error) noexcept {
return error == ERROR_BROKEN_PIPE || error == ERROR_NO_DATA ||
error == ERROR_PIPE_NOT_CONNECTED;
}
Result<void> initialize_pipe_security(PipeSecurity& security) {
DWORD system_sid_size = static_cast<DWORD>(sizeof(security.system_sid));
if (!CreateWellKnownSid(
WinLocalSystemSid, nullptr, security.system_sid, &system_sid_size)) {
return Result<void>{{service_error(
"Create local system SID", GetLastError())}};
}
DWORD administrators_sid_size =
static_cast<DWORD>(sizeof(security.administrators_sid));
if (!CreateWellKnownSid(
WinBuiltinAdministratorsSid, nullptr,
security.administrators_sid, &administrators_sid_size)) {
return Result<void>{{service_error(
"Create administrators SID", GetLastError())}};
}
const DWORD acl_size = static_cast<DWORD>(sizeof(security.acl_storage));
if (!InitializeAcl(pipe_acl(security), acl_size, ACL_REVISION)) {
return Result<void>{{service_error("Initialize pipe ACL", GetLastError())}};
}
if (!AddAccessAllowedAce(
pipe_acl(security), ACL_REVISION, GENERIC_ALL, security.system_sid)) {
return Result<void>{{service_error(
"Allow SYSTEM pipe access", GetLastError())}};
}
if (!AddAccessAllowedAce(
pipe_acl(security), ACL_REVISION, GENERIC_ALL,
security.administrators_sid)) {
return Result<void>{{service_error(
"Allow Administrators pipe access", GetLastError())}};
}
if (!InitializeSecurityDescriptor(
&security.descriptor, SECURITY_DESCRIPTOR_REVISION)) {
return Result<void>{{service_error(
"Initialize pipe security descriptor", GetLastError())}};
}
if (!SetSecurityDescriptorDacl(
&security.descriptor, TRUE, pipe_acl(security), FALSE)) {
return Result<void>{{service_error("Set pipe DACL", GetLastError())}};
}
return Result<void>{};
}
void cancel_overlapped(HANDLE file, OVERLAPPED& overlapped) {
CancelIoEx(file, &overlapped);
DWORD transferred = 0;
GetOverlappedResult(file, &overlapped, &transferred, TRUE);
}
IoResult wait_overlapped(
HANDLE file,
OVERLAPPED& overlapped,
HANDLE stop_event,
DWORD& transferred,
Error& error) {
HANDLE events[] = {overlapped.hEvent, stop_event};
const DWORD result = WaitForMultipleObjects(2, events, FALSE, INFINITE);
if (result == WAIT_OBJECT_0) {
transferred = 0;
if (GetOverlappedResult(file, &overlapped, &transferred, FALSE)) {
return IoResult::completed;
}
const DWORD code = GetLastError();
if (is_client_disconnect(code)) {
return IoResult::disconnected;
}
if (code == ERROR_OPERATION_ABORTED &&
WaitForSingleObject(stop_event, 0) == WAIT_OBJECT_0) {
return IoResult::stopped;
}
error = service_error("Complete service pipe I/O", code);
return IoResult::failed;
}
if (result == WAIT_OBJECT_0 + 1) {
cancel_overlapped(file, overlapped);
return IoResult::stopped;
}
const DWORD code = result == WAIT_FAILED ? GetLastError() : result;
error = service_error("Wait for service pipe I/O", code);
return IoResult::failed;
}
IoResult read_command_line(
HANDLE pipe,
HANDLE stop_event,
std::string& command,
bool& command_ready,
Error& error) {
command.clear();
command_ready = false;
char buffer[kBufferSize];
for (;;) {
if (WaitForSingleObject(stop_event, 0) == WAIT_OBJECT_0) {
return IoResult::stopped;
}
OVERLAPPED overlapped{};
const ScopedHandle event(CreateEventW(nullptr, TRUE, FALSE, nullptr), nullptr);
if (!event.valid()) {
error = service_error("Create service read event", GetLastError());
return IoResult::failed;
}
overlapped.hEvent = event.get();
DWORD read = 0;
if (!ReadFile(
pipe,
buffer,
static_cast<DWORD>(sizeof(buffer)),
&read,
&overlapped)) {
const DWORD code = GetLastError();
if (code != ERROR_IO_PENDING) {
if (is_client_disconnect(code)) {
command_ready = !command.empty();
return IoResult::disconnected;
}
error = service_error("Read service command", code);
return IoResult::failed;
}
DWORD transferred = 0;
const auto result = wait_overlapped(
pipe, overlapped, stop_event, transferred, error);
if (result == IoResult::completed) {
read = transferred;
} else {
if (result == IoResult::disconnected) {
command_ready = !command.empty();
}
return result;
}
}
if (read == 0) {
command_ready = !command.empty();
return IoResult::disconnected;
}
const auto end = buffer + static_cast<std::size_t>(read);
const auto newline = std::find(buffer, end, '\n');
const auto count = static_cast<std::size_t>(newline - buffer);
if (count > kMaximumServiceMessageBytes - command.size()) {
error = Error{
ErrorCode::invalid_argument,
"Service command exceeds the maximum message size"};
return IoResult::failed;
}
command.append(buffer, count);
if (newline != end) {
if (!command.empty() && command.back() == '\r') {
command.pop_back();
}
command_ready = true;
return IoResult::completed;
}
}
}
IoResult write_all(
HANDLE pipe,
HANDLE stop_event,
const std::string& data,
Error& error) {
if (data.size() > kMaximumServiceMessageBytes) {
error = Error{
ErrorCode::invalid_argument,
"Service response exceeds the maximum message size"};
return IoResult::failed;
}
std::size_t offset = 0;
while (offset < data.size()) {
if (WaitForSingleObject(stop_event, 0) == WAIT_OBJECT_0) {
return IoResult::stopped;
}
OVERLAPPED overlapped{};
const ScopedHandle event(CreateEventW(nullptr, TRUE, FALSE, nullptr), nullptr);
if (!event.valid()) {
error = service_error("Create service write event", GetLastError());
return IoResult::failed;
}
overlapped.hEvent = event.get();
const DWORD chunk = static_cast<DWORD>(
std::min<std::size_t>(data.size() - offset, kBufferSize));
DWORD written = 0;
if (!WriteFile(
pipe,
data.data() + offset,
chunk,
&written,
&overlapped)) {
const DWORD code = GetLastError();
if (code != ERROR_IO_PENDING) {
if (is_client_disconnect(code)) {
return IoResult::disconnected;
}
error = service_error("Write service response", code);
return IoResult::failed;
}
DWORD transferred = 0;
const auto result = wait_overlapped(
pipe, overlapped, stop_event, transferred, error);
if (result == IoResult::completed) {
written = transferred;
} else {
return result;
}
}
if (written == 0) {
error = Error{
ErrorCode::service_error,
"Write service response returned zero bytes"};
return IoResult::failed;
}
offset += written;
}
return IoResult::completed;
}
}
Result<void> send_service_command(
std::string_view command,
std::string& response) {
response.clear();
if (command.size() > kMaximumServiceMessageBytes) {
return Result<void>{{Error{
ErrorCode::invalid_argument,
"Service command exceeds the maximum message size"}}};
}
const auto service_active = p2unlock_service_is_active();
if (!service_active.has_value()) {
return Result<void>{{service_active.error()}};
}
HANDLE raw_pipe = INVALID_HANDLE_VALUE;
const auto pipe_deadline = GetTickCount64() + 30000;
DWORD last_open_error = ERROR_FILE_NOT_FOUND;
for (;;) {
const auto before_open = GetTickCount64();
if (!detail::should_retry_service_pipe_open(
last_open_error, before_open, pipe_deadline, service_active.get())) {
return Result<void>{{service_error(
"Open P2UNLOCK service pipe", last_open_error)}};
}
raw_pipe = CreateFileW(
kPipeName,
GENERIC_READ | GENERIC_WRITE,
0,
nullptr,
OPEN_EXISTING,
FILE_ATTRIBUTE_NORMAL,
nullptr);
if (raw_pipe != INVALID_HANDLE_VALUE) {
if (GetTickCount64() >= pipe_deadline) {
CloseHandle(raw_pipe);
return Result<void>{{service_error(
"Open P2UNLOCK service pipe", ERROR_SEM_TIMEOUT)}};
}
break;
}
const DWORD code = GetLastError();
last_open_error = code;
const auto now = GetTickCount64();
if (!detail::should_retry_service_pipe_open(
code, now, pipe_deadline, service_active.get())) {
return Result<void>{{service_error("Open P2UNLOCK service pipe", code)}};
}
const DWORD remaining = static_cast<DWORD>(
std::min<std::uint64_t>(pipe_deadline - now, MAXDWORD));
if (code == ERROR_FILE_NOT_FOUND) {
Sleep(std::min<DWORD>(50, remaining));
continue;
}
if (!WaitNamedPipeW(kPipeName, remaining)) {
const DWORD wait_error = GetLastError();
const auto wait_now = GetTickCount64();
if (wait_error == ERROR_FILE_NOT_FOUND &&
detail::should_retry_service_pipe_open(
wait_error, wait_now, pipe_deadline, service_active.get())) {
last_open_error = wait_error;
Sleep(std::min<DWORD>(
50,
static_cast<DWORD>(
std::min<std::uint64_t>(
pipe_deadline - wait_now, MAXDWORD))));
continue;
}
return Result<void>{{service_error(
"Wait for P2UNLOCK service pipe", wait_error)}};
}
}
const ScopedHandle pipe(raw_pipe);
if (!pipe.valid()) {
return Result<void>{{service_error(
"Open P2UNLOCK service pipe", GetLastError())}};
}
std::string payload(command);
payload.push_back('\n');
std::size_t offset = 0;
while (offset < payload.size()) {
const DWORD chunk = static_cast<DWORD>(
std::min<std::size_t>(payload.size() - offset, kBufferSize));
DWORD written = 0;
if (!WriteFile(
pipe.get(),
payload.data() + offset,
chunk,
&written,
nullptr)) {
return Result<void>{{service_error("Write service command", GetLastError())}};
}
if (written == 0) {
return Result<void>{{Error{
ErrorCode::service_error,
"Write service command returned zero bytes"}}};
}
offset += written;
}
char buffer[kBufferSize];
for (;;) {
DWORD read = 0;
if (!ReadFile(
pipe.get(),
buffer,
static_cast<DWORD>(sizeof(buffer)),
&read,
nullptr)) {
const DWORD code = GetLastError();
if (is_client_disconnect(code)) {
break;
}
return Result<void>{{service_error("Read service response", code)}};
}
if (read == 0) {
break;
}
if (static_cast<std::size_t>(read) >
kMaximumServiceMessageBytes - response.size()) {
return Result<void>{{Error{
ErrorCode::service_error,
"P2UNLOCK service response exceeds the maximum message size"}}};
}
response.append(buffer, static_cast<std::size_t>(read));
}
return Result<void>{};
}
Result<void> serve_service_commands(
    HANDLE stop_event,
    const std::function<std::string(std::string)>& handler) {
if (stop_event == nullptr) {
return Result<void>{{service_error(
"Service stop event is unavailable", ERROR_INVALID_HANDLE)}};
}
PipeSecurity pipe_security{};
const auto secured = initialize_pipe_security(pipe_security);
if (!secured.has_value()) {
return Result<void>{{secured.error()}};
}
SECURITY_ATTRIBUTES pipe_attributes{};
pipe_attributes.nLength = sizeof(pipe_attributes);
pipe_attributes.lpSecurityDescriptor = &pipe_security.descriptor;
pipe_attributes.bInheritHandle = FALSE;
for (;;) {
if (WaitForSingleObject(stop_event, 0) == WAIT_OBJECT_0) {
break;
}
const ScopedHandle pipe(CreateNamedPipeW(
kPipeName,
PIPE_ACCESS_DUPLEX | FILE_FLAG_OVERLAPPED,
PIPE_TYPE_BYTE | PIPE_READMODE_BYTE | PIPE_WAIT |
PIPE_REJECT_REMOTE_CLIENTS,
PIPE_UNLIMITED_INSTANCES,
kPipeBufferSize,
kPipeBufferSize,
NMPWAIT_USE_DEFAULT_WAIT,
&pipe_attributes));
if (!pipe.valid()) {
const DWORD code = GetLastError();
if (WaitForSingleObject(stop_event, 0) == WAIT_OBJECT_0) {
break;
}
return Result<void>{{service_error("Create P2UNLOCK service pipe", code)}};
}
OVERLAPPED connect{};
const ScopedHandle connect_event(
CreateEventW(nullptr, TRUE, FALSE, nullptr),
nullptr);
if (!connect_event.valid()) {
return Result<void>{{service_error(
"Create service connection event", GetLastError())}};
}
connect.hEvent = connect_event.get();
BOOL connected = ConnectNamedPipe(pipe.get(), &connect);
DWORD connect_error = connected ? NO_ERROR : GetLastError();
if (!connected && connect_error == ERROR_IO_PENDING) {
DWORD transferred = 0;
Error connect_failure{};
const auto result = wait_overlapped(
 pipe.get(),
 connect,
 stop_event,
transferred,
connect_failure);
if (result == IoResult::stopped) {
break;
}
if (result == IoResult::failed) {
return Result<void>{{connect_failure}};
}
if (result == IoResult::disconnected) {
continue;
}
connected = TRUE;
} else if (!connected && connect_error == ERROR_PIPE_CONNECTED) {
connected = TRUE;
} else if (!connected) {
if (is_client_disconnect(connect_error)) {
continue;
}
return Result<void>{{service_error(
"Connect P2UNLOCK service pipe", connect_error)}};
}
std::string command;
bool command_ready = false;
Error read_failure{};
const auto read_result = read_command_line(
 pipe.get(),
 stop_event,
command,
command_ready,
read_failure);
if (read_result == IoResult::stopped) {
break;
}
if (read_result == IoResult::failed) {
return Result<void>{{read_failure}};
}
if (!command_ready) {
continue;
}
std::string response_text;
try {
response_text = handler(command);
} catch (...) {
return Result<void>{{Error{
ErrorCode::service_error,
"P2UNLOCK service command handler threw an exception"}}};
}
Error write_failure{};
const auto write_result = write_all(
 pipe.get(),
 stop_event,
response_text,
write_failure);
if (write_result == IoResult::stopped) {
break;
}
if (write_result == IoResult::failed) {
return Result<void>{{write_failure}};
}
if (!FlushFileBuffers(pipe.get())) {
const DWORD flush_error = GetLastError();
if (WaitForSingleObject(stop_event, 0) == WAIT_OBJECT_0) {
break;
}
if (!is_client_disconnect(flush_error)) {
return Result<void>{{service_error(
"Flush P2UNLOCK service response", flush_error)}};
}
}
DisconnectNamedPipe(pipe.get());
}
return Result<void>{};
}
}
namespace pseries::platform {
namespace {
std::mutex g_seavo_mutex;
std::mutex g_profile_error_mutex;
std::string g_last_profile_error;
std::atomic_bool g_method2_pause_requested{false};
std::atomic_bool g_gen2_profile_ready{false};
std::atomic_bool g_method2_fallback_active{false};
std::atomic_bool g_service_stop{false};
std::string g_last_profile_key;
std::string g_last_attempted_key;
std::string g_method1_attempted_key;
std::mutex g_method1_passed_key_mutex;
std::string g_method1_passed_key;
bool method1_passed_profile_matches(std::string_view key) {
std::lock_guard<std::mutex> guard(g_method1_passed_key_mutex);
return g_method1_passed_key == key;
}
void set_method1_passed_profile_key(std::string key) {
std::lock_guard<std::mutex> guard(g_method1_passed_key_mutex);
g_method1_passed_key = std::move(key);
}
void clear_method1_passed_profile_key() {
std::lock_guard<std::mutex> guard(g_method1_passed_key_mutex);
g_method1_passed_key.clear();
}
constexpr DWORD kWatchdogInitialBackoffMs = 1000;
constexpr DWORD kWatchdogMaxBackoffMs = 30000;
constexpr DWORD kWatchdogPollIntervalMs = 250;
DWORD g_watchdog_backoff_ms = kWatchdogInitialBackoffMs;
std::chrono::steady_clock::time_point g_watchdog_next_attempt{};
const wchar_t p104_journal_path[] = L"C:\\ProgramData\\P2UNLOCK\\p104.state";
void set_last_profile_error(const std::string& error) {
std::lock_guard<std::mutex> guard(g_profile_error_mutex);
g_last_profile_error = error;
}
std::string last_profile_error() {
std::lock_guard<std::mutex> guard(g_profile_error_mutex);
return g_last_profile_error;
}
class Method2PauseGuard final {
public:
Method2PauseGuard() noexcept {
g_method2_pause_requested.store(true);
}
Method2PauseGuard(const Method2PauseGuard&) = delete;
Method2PauseGuard& operator=(const Method2PauseGuard&) = delete;
~Method2PauseGuard() {
g_method2_pause_requested.store(false);
g_method2_fallback_active.store(false);
g_gen2_profile_ready.store(false);
{
std::lock_guard<std::mutex> guard(g_seavo_mutex);
g_last_profile_key.clear();
}
}
};
void reset_watchdog_retry() noexcept {
g_watchdog_backoff_ms = kWatchdogInitialBackoffMs;
g_watchdog_next_attempt = std::chrono::steady_clock::now();
}
void schedule_watchdog_retry() noexcept {
g_watchdog_next_attempt = std::chrono::steady_clock::now() +
std::chrono::milliseconds(g_watchdog_backoff_ms);
if (g_watchdog_backoff_ms < kWatchdogMaxBackoffMs / 2) {
g_watchdog_backoff_ms *= 2;
} else {
g_watchdog_backoff_ms = kWatchdogMaxBackoffMs;
}
}
bool watchdog_retry_ready() noexcept {
return std::chrono::steady_clock::now() >= g_watchdog_next_attempt;
}
bool same_profile_file_snapshot(
const WIN32_FILE_ATTRIBUTE_DATA& left,
const WIN32_FILE_ATTRIBUTE_DATA& right) noexcept {
return left.dwFileAttributes == right.dwFileAttributes &&
left.ftCreationTime.dwLowDateTime == right.ftCreationTime.dwLowDateTime &&
left.ftCreationTime.dwHighDateTime == right.ftCreationTime.dwHighDateTime &&
left.ftLastWriteTime.dwLowDateTime == right.ftLastWriteTime.dwLowDateTime &&
left.ftLastWriteTime.dwHighDateTime == right.ftLastWriteTime.dwHighDateTime &&
left.nFileSizeHigh == right.nFileSizeHigh &&
left.nFileSizeLow == right.nFileSizeLow;
}
std::string narrow_text(const std::wstring& value);
std::string compute_p104_driver_fingerprint() {
const auto devices = enumerate_present_pci_devices();
if (!devices.has_value()) {
return "p104-pnp-unavailable";
}
const PciDeviceRecord* gpu = nullptr;
std::size_t matches = 0;
for (const auto& device : devices.get()) {
if (pseries::is_supported_unlock_gpu(
device.identity.vendor_id, device.identity.device_id)) {
gpu = &device;
++matches;
}
}
if (matches != 1 || gpu == nullptr) {
return matches == 0 ? "p104-not-present" : "p104-ambiguous";
}
std::string fingerprint;
const auto append = [&fingerprint](
std::string_view label, const std::wstring& value) {
const std::string encoded = narrow_text(value);
fingerprint.append(label);
fingerprint.push_back('=');
fingerprint += std::to_string(encoded.size());
fingerprint.push_back(':');
fingerprint += encoded;
fingerprint.push_back('|');
};
append("instance", gpu->instance_id);
append("driver-key", gpu->driver_registry_key);
append("version", gpu->driver_version);
append("provider", gpu->driver_provider);
append("inf", gpu->driver_inf_path);
return fingerprint;
}
std::string current_p104_driver_fingerprint() {
static std::mutex cache_mutex;
static std::string cached_fingerprint;
static std::uint64_t checked_at_ms = 0;
std::lock_guard<std::mutex> lock(cache_mutex);
const std::uint64_t now = GetTickCount64();
if (!cached_fingerprint.empty() && now >= checked_at_ms &&
now - checked_at_ms < 2000) {
return cached_fingerprint;
}
cached_fingerprint = compute_p104_driver_fingerprint();
checked_at_ms = now;
return cached_fingerprint;
}
std::string profile_key(const P104ServiceProfile& profile) {
const auto serialized = serialize_p104_service_profile(profile);
if (!serialized.has_value()) {
return {};
}
return detail::method_policy_cache_key(
serialized.get(), current_p104_driver_fingerprint());
}
void update_gen2_profile_readiness(
const P104ServiceProfile* profile,
const P104DeclarationStatus& status) {
if (profile == nullptr) {
g_gen2_profile_ready.store(false);
return;
}
const auto generation = p104_profile_generation(profile->profile);
const bool ready = generation.has_value()
? detail::gen2_readiness_after_status(
g_gen2_profile_ready.load(),
generation.get(),
status.gpu_link.link,
status.upstream_link.link)
: false;
g_gen2_profile_ready.store(ready);
}
std::string narrow_text(const std::wstring& value) {
if (value.size() > static_cast<std::size_t>(
std::numeric_limits<int>::max())) {
return {};
}
const auto input_length = static_cast<int>(value.size());
const int length = WideCharToMultiByte(
CP_UTF8, 0, value.data(), input_length,
nullptr, 0, nullptr, nullptr);
if (length <= 0) {
return {};
}
std::string result(static_cast<std::size_t>(length), '\0');
const int written = WideCharToMultiByte(
CP_UTF8, 0, value.data(), input_length,
result.data(), length, nullptr, nullptr);
if (written != length) {
return {};
}
return result;
}
std::wstring wide_text(const std::string& value) {
if (value.size() > static_cast<std::size_t>(
std::numeric_limits<int>::max())) {
return {};
}
const auto input_length = static_cast<int>(value.size());
const int length = MultiByteToWideChar(
CP_UTF8, 0, value.data(), input_length,
nullptr, 0);
if (length <= 0) {
return {};
}
std::wstring result(static_cast<std::size_t>(length), L'\0');
const int written = MultiByteToWideChar(
CP_UTF8, 0, value.data(), input_length,
result.data(), length);
if (written != length) {
return {};
}
return result;
}
std::wstring driver_for_profile(const P104ServiceProfile& profile) {
if (profile.driver_path.empty()) {
return default_driver_path();
}
return wide_text(profile.driver_path);
}
Result<P104DeclarationRequest> declaration_request_for_target(
const std::wstring& driver_path,
const TargetTopology& target) {
P104DeclarationRequest request{};
request.driver_path = driver_path;
request.gpu_bdf = target.gpu_bdf;
request.upstream_bdf = target.upstream_bdf;
request.gpu_vendor_id = target.gpu_vendor_id;
request.gpu_device_id = target.gpu_device_id;
request.upstream_vendor_id = target.upstream_vendor_id;
request.upstream_device_id = target.upstream_device_id;
request.allocations = target.allocations;
return Result<P104DeclarationRequest>{std::move(request)};
}
Result<P104DeclarationRequest> declaration_request_for_driver(
const std::wstring& driver_path) {
const auto target = resolve_p104_target_topology(driver_path);
if (!target.has_value()) {
return Result<P104DeclarationRequest>{{target.error()}};
}
return declaration_request_for_target(driver_path, target.get());
}
Result<P104UnlockRequest> unlock_request_for_driver(
const std::wstring& driver_path) {
const auto target = resolve_p104_target_topology(driver_path);
if (!target.has_value()) {
return Result<P104UnlockRequest>{{target.error()}};
}
P104UnlockRequest request{};
request.driver_path = driver_path;
request.journal_path = p104_journal_path;
request.gpu_instance_id = target.get().gpu.instance_id;
request.gpu_bdf = target.get().gpu_bdf;
request.upstream_bdf = target.get().upstream_bdf;
request.gpu_vendor_id = target.get().gpu_vendor_id;
request.gpu_device_id = target.get().gpu_device_id;
request.upstream_vendor_id = target.get().upstream_vendor_id;
request.upstream_device_id = target.get().upstream_device_id;
request.allocations = target.get().allocations;
return Result<P104UnlockRequest>{std::move(request)};
}
Result<P104Profile> detect_current_profile_for_driver(
const std::wstring& driver_path) {
const auto target = resolve_p104_target_topology(driver_path);
if (!target.has_value()) {
return Result<P104Profile>{{target.error()}};
}
const auto loaded = SeavoBackend::load(driver_path);
if (!loaded.has_value()) {
return Result<P104Profile>{{loaded.error()}};
}
const auto gpu = inspect_pcie_link(
*loaded.get(), target.get().allocations, target.get().gpu_bdf);
const auto upstream = inspect_pcie_link(
*loaded.get(), target.get().allocations, target.get().upstream_bdf);
static_cast<void>(loaded.get()->close());
if (!gpu.has_value() || !upstream.has_value()) {
return Result<P104Profile>{{Error{
ErrorCode::hardware_not_found,
"Could not read the P104 and upstream PCIe links"}}};
}
const auto generation = gpu.get().link.current_generation;
const auto lanes = gpu.get().link.negotiated_width.lanes;
if ((generation != LinkGeneration::gen1 &&
generation != LinkGeneration::gen2) ||
upstream.get().link.current_generation != generation ||
upstream.get().link.negotiated_width.lanes != lanes ||
gpu.get().link.training_state != LinkTrainingState::stable ||
upstream.get().link.training_state != LinkTrainingState::stable) {
return Result<P104Profile>{{Error{
ErrorCode::invalid_recovery_state,
"The P104 and upstream links must both be stable at the same Gen1 or Gen2 speed"}}};
}
return make_p104_profile(generation, lanes);
}
std::string service_error(const char* operation, const Error& error) {
return "ERR " + std::string(operation) + ": " + error.message;
}
const char* link_generation_text(LinkGeneration generation) {
switch (generation) {
case LinkGeneration::gen1:
return "Gen1";
case LinkGeneration::gen2:
return "Gen2";
case LinkGeneration::gen3:
return "Gen3";
case LinkGeneration::gen4:
return "Gen4";
case LinkGeneration::gen5:
return "Gen5";
default:
return "unknown";
}
}
std::string bdf_text(const PciBdf& bdf) {
std::ostringstream stream;
stream << std::hex << std::uppercase << std::setfill('0')
<< std::setw(4) << bdf.domain << ':'
<< std::setw(2) << static_cast<unsigned>(bdf.bus) << ':'
<< std::setw(2) << static_cast<unsigned>(bdf.device) << '.'
<< std::setw(1) << static_cast<unsigned>(bdf.function);
return stream.str();
}
std::string pci_id_text(std::uint16_t vendor_id, std::uint16_t device_id) {
std::ostringstream stream;
stream << std::hex << std::uppercase << std::setfill('0')
<< std::setw(4) << vendor_id << ':' << std::setw(4) << device_id;
return stream.str();
}
void append_link_fields(
std::string& response,
const char* prefix,
const PciLinkInspection& inspection,
const PciBdf& bdf) {
const std::string name(prefix);
const auto& link = inspection.link;
response += " " + name + "_bdf=" + bdf_text(bdf);
response += " " + name + "_id=" +
pci_id_text(inspection.vendor_id, inspection.device_id);
response += " " + name + "_generation=" +
link_generation_text(link.current_generation);
response += " " + name + "_width=" +
(link.negotiated_width.lanes != 0
? std::to_string(link.negotiated_width.lanes)
: "unknown");
response += " " + name + "_max_generation=" +
(link.maximum_generation.has_value()
? link_generation_text(*link.maximum_generation)
: "unknown");
response += " " + name + "_max_width=" +
(link.maximum_width.has_value() && link.maximum_width->lanes != 0
? std::to_string(link.maximum_width->lanes)
: "unknown");
response += " " + name + "_training=" +
(link.training_state == LinkTrainingState::stable
? "clear"
: link.training_state == LinkTrainingState::training
? "active"
: "unknown");
}
std::string handle_service_command(const std::string& command) {
std::istringstream stream(command);
std::string verb;
stream >> verb;
if (verb == "PING") {
return "OK pong";
}
if (verb == "WAIT_GEN2") {
const auto profile = load_p104_service_profile();
if (!profile.has_value()) {
if (profile.error().message == "No unlock profile is saved") {
return detail::gen2_readiness_response(false, false);
}
return service_error("read saved profile", profile.error());
}
const auto generation =
p104_profile_generation(profile.get().profile);
if (!generation.has_value()) {
return service_error("read saved profile generation", generation.error());
}
if (generation.get() != LinkGeneration::gen2) {
return detail::gen2_readiness_response(false, false);
}
if (g_gen2_profile_ready.load()) {
const auto key = profile_key(profile.get());
const bool method1_passed = method1_passed_profile_matches(key);
return std::string("OK gen2=ready profile=") +
p104_profile_name(profile.get().profile) +
(method1_passed ? " method=method1" : " method=method2");
}
return detail::gen2_readiness_response(
true, false, last_profile_error());
}
if (verb == "SUMMARY" && g_method2_fallback_active.load()) {
const auto profile = load_p104_service_profile();
if (!profile.has_value()) {
return service_error("read saved profile", profile.error());
}
const auto monitor = load_p104_monitor_status();
if (!monitor.has_value()) {
return service_error("read Method 2 status", monitor.error());
}
if (monitor.get().process_id != GetCurrentProcessId() ||
monitor.get().process_started_token !=
p104_process_started_token(GetCurrentProcess()) ||
!p104_monitor_status_is_fresh(monitor.get())) {
return "ERR Method 2 status is stale or belongs to a different service instance";
}
const auto& sample = monitor.get().sample;
const std::string execution = monitor.get().event;
const bool stable_gen2 = sample.readable &&
sample.gpu_speed == 2 && sample.upstream_speed == 2 &&
sample.gpu_width != 0 &&
sample.gpu_width == sample.upstream_width &&
!sample.gpu_training && !sample.upstream_training;
std::string response = std::string("OK profile=") +
p104_profile_name(profile.get().profile) +
" method2=background execution=" + execution +
" method1=" + (monitor.get().method1_passed ? "passed" : "failed") +
" status=" + (stable_gen2 ? "gen2-stable" : "link-not-stable") +
" gpu_generation=" + std::to_string(sample.gpu_speed) +
" gpu_width=" + std::to_string(sample.gpu_width) +
" gpu_training=" +
(sample.gpu_training ? "active" : "clear") +
" bridge_generation=" + std::to_string(sample.upstream_speed) +
" bridge_width=" + std::to_string(sample.upstream_width) +
" bridge_training=" +
(sample.upstream_training ? "active" : "clear");
return response;
}
Method2PauseGuard method2_pause;
std::lock_guard<std::mutex> guard(g_seavo_mutex);
if (verb == "SUMMARY") {
const auto profile = load_p104_service_profile();
const auto driver = profile.has_value()
? driver_for_profile(profile.get())
: default_driver_path();
const auto request = declaration_request_for_driver(driver);
if (!request.has_value()) {
return "ERR " + request.error().message;
}
const auto status = inspect_p104_declaration(request.get());
if (!status.has_value()) {
return "ERR " + status.error().message;
}
update_gen2_profile_readiness(
profile.has_value() ? &profile.get() : nullptr, status.get());
std::string response = std::string("OK profile=") +
(profile.has_value() ? p104_profile_name(profile.get().profile) : "none") +
" declared=" + std::to_string(status.get().declared_width) +
" negotiated=" + std::to_string(status.get().negotiated_width);
response += std::string(" method2=") +
(g_method2_fallback_active.load() ? "background" : "inactive");
response += " service=running";
append_link_fields(
response, "gpu", status.get().gpu_link, request.get().gpu_bdf);
append_link_fields(
response, "upstream", status.get().upstream_link,
request.get().upstream_bdf);
return response;
}
if (verb == "STATUS") {
const auto profile = load_p104_service_profile();
const auto driver = profile.has_value()
? driver_for_profile(profile.get())
: default_driver_path();
const auto request = declaration_request_for_driver(driver);
if (!request.has_value()) {
return "ERR " + request.error().message;
}
const auto status = inspect_p104_declaration(request.get());
if (!status.has_value()) {
return "ERR " + status.error().message;
}
update_gen2_profile_readiness(
profile.has_value() ? &profile.get() : nullptr, status.get());
const char* const profile_name = profile.has_value()
? p104_profile_name(profile.get().profile)
: (profile.error().message == "No unlock profile is saved"
? "none"
: "unavailable");
std::string response = std::string("OK profile=") + profile_name +
" service=running";
append_link_fields(
response, "gpu", status.get().gpu_link, request.get().gpu_bdf);
append_link_fields(
response, "upstream", status.get().upstream_link,
request.get().upstream_bdf);
return response;
}
if (verb == "WIDTH") {
std::string value;
stream >> value;
unsigned lanes = 0;
if (value == "8") {
lanes = 8;
} else if (value == "16") {
lanes = 16;
} else {
return "ERR width must be 8 or 16";
}
const auto profile_before_width = load_p104_service_profile();
if (!profile_before_width.has_value() &&
profile_before_width.error().message != "No unlock profile is saved") {
return service_error("read profile before width change",
profile_before_width.error());
}
bool previous_method1_mode = false;
bool previous_gen2_profile = false;
if (profile_before_width.has_value()) {
const auto generation =
p104_profile_generation(profile_before_width.get().profile);
if (!generation.has_value()) {
return service_error("read profile generation before width change",
generation.error());
}
previous_gen2_profile = generation.get() == LinkGeneration::gen2;
}
if (previous_gen2_profile && g_method2_fallback_active.load()) {
const auto worker_mode = active_method1_monitor_mode();
if (!worker_mode.has_value()) {
return service_error("read active Gen2 mode before width change",
worker_mode.error());
}
previous_method1_mode = worker_mode.get();
}
auto applied = apply_p104_width(static_cast<std::uint8_t>(lanes));
const auto current_profile = load_p104_service_profile();
bool gen2_profile = false;
if (current_profile.has_value()) {
const auto generation =
p104_profile_generation(current_profile.get().profile);
gen2_profile = generation.has_value() &&
generation.get() == LinkGeneration::gen2;
}
const bool method2_active =
gen2_profile && g_method2_fallback_active.load();
const auto profile = load_p104_service_profile();
const auto key = profile.has_value() ? profile_key(profile.get()) : std::string{};
if (gen2_profile) {
g_gen2_profile_ready.store(false);
if (method2_active && applied.has_value()) {
g_last_attempted_key = key;
g_last_profile_key.clear();
g_method1_attempted_key = key;
set_method1_passed_profile_key(
detail::method1_mode_after_width_change(
method2_active, previous_method1_mode, gen2_profile, false)
? key
: std::string{});
} else if (!method2_active) {
g_last_attempted_key.clear();
g_last_profile_key.clear();
g_method1_attempted_key.clear();
clear_method1_passed_profile_key();
g_method2_fallback_active.store(false);
} else {
g_last_profile_key.clear();
}
} else {
g_last_attempted_key = key;
g_last_profile_key = applied.has_value() ? key : std::string{};
}
if (applied.has_value()) {
reset_watchdog_retry();
} else {
reset_watchdog_retry();
schedule_watchdog_retry();
}
if (!applied.has_value()) {
return service_error("apply width", applied.error());
}
const auto driver = profile.has_value()
? driver_for_profile(profile.get())
: default_driver_path();
const auto request = declaration_request_for_driver(driver);
if (!request.has_value()) {
return service_error("prepare width verification", request.error());
}
const auto observed = inspect_p104_declaration(request.get());
if (!observed.has_value()) {
return service_error("verify width", observed.error());
}
return std::string("OK requested_width=") + value +
" profile=" + (profile.has_value()
? p104_profile_name(profile.get().profile)
: "none") +
" declared=" + std::to_string(observed.get().declared_width) +
" negotiated=" + std::to_string(observed.get().negotiated_width);
}
if (verb == "GEN") {
std::string value;
stream >> value;
if (value == "2" || value == "gen2" || value == "Gen2") {
if (g_method2_fallback_active.load()) {
const auto active_profile = load_p104_service_profile();
if (!active_profile.has_value()) {
return service_error("read active Gen2 profile", active_profile.error());
}
const auto active_generation =
p104_profile_generation(active_profile.get().profile);
if (!active_generation.has_value()) {
return service_error(
"read active Gen2 profile generation", active_generation.error());
}
if (active_generation.get() == LinkGeneration::gen2 &&
profile_key(active_profile.get()) == g_last_attempted_key) {
return std::string("OK gen=2 mode=auto profile=") +
p104_profile_name(active_profile.get().profile);
}
}
const auto detected = detect_current_p104_profile();
if (!detected.has_value()) {
return service_error("detect current profile before Gen2", detected.error());
}
const auto current_lanes = p104_profile_lanes(detected.get());
if (!current_lanes.has_value()) {
return service_error("read current profile width", current_lanes.error());
}
const std::uint8_t lanes = current_lanes.get();
const auto gen2_profile = make_p104_profile(LinkGeneration::gen2, lanes);
if (!gen2_profile.has_value()) {
return service_error("create Gen2 profile", gen2_profile.error());
}
P104ServiceProfile selected{};
selected.profile = gen2_profile.get();
selected.driver_path = narrow_text(default_driver_path());
const auto saved = save_p104_service_profile(selected);
if (!saved.has_value()) {
return service_error("save Gen2 service profile", saved.error());
}
set_last_profile_error("");
g_last_attempted_key.clear();
g_last_profile_key.clear();
g_method1_attempted_key.clear();
clear_method1_passed_profile_key();
g_method2_fallback_active.store(false);
g_gen2_profile_ready.store(false);
reset_watchdog_retry();
return std::string("OK gen=2 mode=auto profile=") +
p104_profile_name(selected.profile);
}
return "ERR only Gen2 is a supported unlock target";
}
return "ERR unknown-command";
}
SERVICE_STATUS g_status{};
SERVICE_STATUS_HANDLE g_status_handle = nullptr;
std::mutex g_status_mutex;
HANDLE g_stop_event = nullptr;
HANDLE g_watchdog_thread = nullptr;
HANDLE g_ipc_thread = nullptr;
void set_status(DWORD state, DWORD win32_exit_code = NO_ERROR) {
std::lock_guard<std::mutex> guard(g_status_mutex);
g_status.dwCurrentState = state;
g_status.dwWin32ExitCode = win32_exit_code;
if (state == SERVICE_RUNNING) {
g_status.dwControlsAccepted = SERVICE_ACCEPT_STOP | SERVICE_ACCEPT_SHUTDOWN;
g_status.dwCheckPoint = 0;
g_status.dwWaitHint = 0;
} else if (state == SERVICE_STOPPED) {
g_status.dwControlsAccepted = 0;
g_status.dwCheckPoint = 0;
g_status.dwWaitHint = 0;
} else {
g_status.dwControlsAccepted = 0;
++g_status.dwCheckPoint;
g_status.dwWaitHint = 5000;
}
if (g_status_handle != nullptr) {
SetServiceStatus(g_status_handle, &g_status);
}
}
DWORD WINAPI service_control(DWORD control, DWORD, LPVOID, LPVOID) {
if (control == SERVICE_CONTROL_STOP || control == SERVICE_CONTROL_SHUTDOWN) {
g_service_stop.store(true);
set_status(SERVICE_STOP_PENDING);
{
std::lock_guard<std::mutex> guard(g_status_mutex);
if (g_stop_event != nullptr) {
SetEvent(g_stop_event);
}
}
return NO_ERROR;
}
if (control == SERVICE_CONTROL_INTERROGATE) {
std::lock_guard<std::mutex> guard(g_status_mutex);
if (g_status_handle != nullptr) {
SetServiceStatus(g_status_handle, &g_status);
}
}
return NO_ERROR;
}
DWORD WINAPI watchdog_worker(void*) {
bool profile_snapshot_initialized = false;
bool cached_profile_present = false;
WIN32_FILE_ATTRIBUTE_DATA cached_profile_snapshot{};
std::optional<P104ServiceProfile> cached_profile;
const auto profile_path = p104_profile_path();
while (!g_service_stop.load()) {
{
std::lock_guard<std::mutex> guard(g_seavo_mutex);
WIN32_FILE_ATTRIBUTE_DATA current_profile_snapshot{};
const bool profile_stat_ok = GetFileAttributesExW(
profile_path.c_str(), GetFileExInfoStandard,
&current_profile_snapshot) != FALSE;
const DWORD profile_stat_error = profile_stat_ok
? ERROR_SUCCESS : GetLastError();
const bool profile_missing = !profile_stat_ok &&
(profile_stat_error == ERROR_FILE_NOT_FOUND ||
profile_stat_error == ERROR_PATH_NOT_FOUND);
const bool profile_changed = !profile_snapshot_initialized ||
profile_stat_ok != cached_profile_present ||
(profile_stat_ok && !same_profile_file_snapshot(
current_profile_snapshot, cached_profile_snapshot));
const bool retry_profile_load =
!profile_stat_ok && !profile_missing;
if (profile_changed || retry_profile_load) {
const auto loaded_profile = load_p104_service_profile();
if (loaded_profile.has_value()) {
cached_profile = loaded_profile.get();
cached_profile_present = profile_stat_ok;
if (profile_stat_ok) {
cached_profile_snapshot = current_profile_snapshot;
profile_snapshot_initialized = true;
} else {
profile_snapshot_initialized = false;
}
} else if (loaded_profile.error().message ==
"No unlock profile is saved") {
cached_profile.reset();
cached_profile_present = false;
cached_profile_snapshot = {};
profile_snapshot_initialized = profile_missing;
} else if (profile_stat_ok &&
loaded_profile.error().code == ErrorCode::invalid_configuration) {
cached_profile.reset();
cached_profile_present = true;
cached_profile_snapshot = current_profile_snapshot;
profile_snapshot_initialized = true;
} else {
cached_profile.reset();
cached_profile_present = false;
profile_snapshot_initialized = false;
}
}
if (cached_profile.has_value()) {
const auto& profile = *cached_profile;
const auto key = profile_key(profile);
if (key != g_last_attempted_key) {
set_last_profile_error("");
g_last_attempted_key = key;
g_last_profile_key.clear();
g_method1_attempted_key.clear();
clear_method1_passed_profile_key();
g_method2_fallback_active.store(false);
g_gen2_profile_ready.store(false);
reset_watchdog_retry();
}
if (!g_method2_pause_requested.load() &&
key != g_last_profile_key && watchdog_retry_ready()) {
const auto applied = apply_p104_service_profile(profile);
if (applied.has_value()) {
set_last_profile_error("");
if (g_method2_pause_requested.load() &&
detail::should_clear_gen2_profile_key_on_pause(
g_gen2_profile_ready.load(),
g_method2_fallback_active.load())) {
g_last_profile_key.clear();
} else {
g_last_profile_key = key;
}
reset_watchdog_retry();
} else {
g_last_profile_key.clear();
detail::clear_gen2_worker_status_on_failure(
g_method2_fallback_active, g_gen2_profile_ready);
set_last_profile_error(applied.error().message);
const std::string diagnostic =
"P2UNLOCK profile worker failed: " +
applied.error().message + "\n";
OutputDebugStringA(diagnostic.c_str());
schedule_watchdog_retry();
}
}
} else {
set_last_profile_error("");
g_last_profile_key.clear();
g_last_attempted_key.clear();
g_method1_attempted_key.clear();
clear_method1_passed_profile_key();
g_method2_fallback_active.store(false);
g_gen2_profile_ready.store(false);
reset_watchdog_retry();
}
}
if (WaitForSingleObject(g_stop_event, kWatchdogPollIntervalMs) == WAIT_OBJECT_0) {
break;
}
}
return 0;
}
DWORD WINAPI ipc_worker(void*) {
std::uint32_t retry_delay_ms = 0;
while (!g_service_stop.load()) {
std::string failure;
try {
const auto result =
serve_service_commands(g_stop_event, handle_service_command);
if (g_service_stop.load()) {
break;
}
failure = result.has_value()
? "IPC listener returned unexpectedly"
: result.error().message;
} catch (const std::exception& error) {
failure = std::string("IPC listener threw an exception: ") +
error.what();
} catch (...) {
failure = "IPC listener threw an unknown exception";
}
const std::string diagnostic =
"P2UNLOCK IPC worker stopped: " + failure + "\n";
OutputDebugStringA(diagnostic.c_str());
retry_delay_ms =
detail::next_ipc_retry_delay(retry_delay_ms);
const DWORD wait =
WaitForSingleObject(g_stop_event, retry_delay_ms);
if (wait == WAIT_OBJECT_0) {
break;
}
if (wait == WAIT_FAILED) {
const DWORD error = GetLastError();
const std::string diagnostic =
"P2UNLOCK IPC supervisor could not wait for service stop (" +
std::to_string(error) + "); using a bounded retry delay.\n";
OutputDebugStringA(diagnostic.c_str());
if (!g_service_stop.load()) {
Sleep(retry_delay_ms);
}
}
}
return 0;
}
void WINAPI service_main(DWORD, LPWSTR*) {
g_status.dwServiceType = SERVICE_WIN32_OWN_PROCESS;
g_status.dwControlsAccepted = 0;
g_status.dwCurrentState = SERVICE_START_PENDING;
g_status.dwWin32ExitCode = NO_ERROR;
g_status.dwCheckPoint = 0;
g_status.dwWaitHint = 5000;
const auto status_handle = RegisterServiceCtrlHandlerExW(
kP2UnlockServiceName, service_control, nullptr);
{
std::lock_guard<std::mutex> guard(g_status_mutex);
g_status_handle = status_handle;
}
if (status_handle == nullptr) {
return;
}
set_status(SERVICE_START_PENDING);
g_stop_event = CreateEventW(nullptr, TRUE, FALSE, nullptr);
if (g_stop_event == nullptr) {
set_status(SERVICE_STOPPED, GetLastError());
return;
}
g_service_stop.store(false);
g_watchdog_thread = CreateThread(nullptr, 0, watchdog_worker, nullptr, 0, nullptr);
DWORD thread_error =
g_watchdog_thread == nullptr ? GetLastError() : NO_ERROR;
g_ipc_thread = CreateThread(nullptr, 0, ipc_worker, nullptr, 0, nullptr);
if (g_ipc_thread == nullptr && thread_error == NO_ERROR) {
thread_error = GetLastError();
}
if (g_watchdog_thread == nullptr || g_ipc_thread == nullptr) {
if (thread_error == NO_ERROR) {
thread_error = ERROR_GEN_FAILURE;
}
g_service_stop.store(true);
SetEvent(g_stop_event);
if (g_watchdog_thread != nullptr) {
WaitForSingleObject(g_watchdog_thread, INFINITE);
CloseHandle(g_watchdog_thread);
g_watchdog_thread = nullptr;
}
if (g_ipc_thread != nullptr) {
WaitForSingleObject(g_ipc_thread, INFINITE);
CloseHandle(g_ipc_thread);
g_ipc_thread = nullptr;
}
{
std::lock_guard<std::mutex> guard(g_status_mutex);
CloseHandle(g_stop_event);
g_stop_event = nullptr;
}
set_status(SERVICE_STOPPED, thread_error);
return;
}
set_status(SERVICE_RUNNING);
WaitForSingleObject(g_watchdog_thread, INFINITE);
g_service_stop.store(true);
if (g_stop_event != nullptr) {
SetEvent(g_stop_event);
}
WaitForSingleObject(g_ipc_thread, INFINITE);
CloseHandle(g_watchdog_thread);
CloseHandle(g_ipc_thread);
{
std::lock_guard<std::mutex> guard(g_status_mutex);
CloseHandle(g_stop_event);
g_stop_event = nullptr;
}
g_watchdog_thread = nullptr;
g_ipc_thread = nullptr;
set_status(SERVICE_STOPPED);
}
}
Result<void> apply_p104_service_profile_once(
const P104ServiceProfile& profile,
bool method2_recovery = false) {
P104HardwareWriteGuard writer;
if (!writer.acquired()) {
return Result<void>{{writer.error()}};
}
const auto lanes = p104_profile_lanes(profile.profile);
if (!lanes.has_value()) {
return Result<void>{{lanes.error()}};
}
const auto generation = p104_profile_generation(profile.profile);
if (!generation.has_value()) {
return Result<void>{{generation.error()}};
}
const auto driver_path = driver_for_profile(profile);
const auto target = resolve_p104_target_topology(driver_path);
if (!target.has_value()) {
return Result<void>{{target.error()}};
}
const auto declaration =
declaration_request_for_target(driver_path, target.get());
if (!declaration.has_value()) {
return Result<void>{{declaration.error()}};
}
const auto declaration_status =
inspect_p104_declaration(declaration.get());
if (!declaration_status.has_value()) {
return Result<void>{{declaration_status.error()}};
}
if (!p104_width_target_supported(
declaration_status.get().upstream_link.link, lanes.get())) {
return Result<void>{{Error{
ErrorCode::unsupported,
"Requested x" + std::to_string(lanes.get()) +
" exceeds the upstream bridge's reported maximum width"}}};
}
P104UnlockRequest unlock{};
unlock.driver_path = driver_path;
unlock.journal_path = p104_journal_path;
unlock.gpu_instance_id = target.get().gpu.instance_id;
unlock.gpu_bdf = target.get().gpu_bdf;
unlock.upstream_bdf = target.get().upstream_bdf;
unlock.gpu_vendor_id = target.get().gpu_vendor_id;
unlock.gpu_device_id = target.get().gpu_device_id;
unlock.upstream_vendor_id = target.get().upstream_vendor_id;
unlock.upstream_device_id = target.get().upstream_device_id;
unlock.allocations = target.get().allocations;
unlock.target_lanes = lanes.get();
unlock.gpu_link_control_2_width =
detail::gpu_link_control_2_write_width(method2_recovery);
unlock.target_generation = generation.get();
const auto recovered = reconcile_p104_journal(unlock);
if (!recovered.has_value()) {
return recovered;
}
const auto preselect = execute_p104_decorative_x16(declaration.get());
if (!preselect.has_value()) {
return Result<void>{{preselect.error()}};
}
const auto preview = inspect_p104_plan(unlock);
if (!preview.has_value()) {
return Result<void>{{preview.error()}};
}
if (!preview.get().already_target) {
const auto committed = execute_p104_unlock(unlock);
if (!committed.has_value()) {
return Result<void>{{committed.error()}};
}
}
const auto applied = execute_p104_decorative_x16(declaration.get());
if (!applied.has_value()) {
return Result<void>{{applied.error()}};
}
return clear_transaction_journal(p104_journal_path);
}
Result<void> apply_p104_width_phase(
const std::wstring& driver_path, std::uint8_t lanes);
Result<void> apply_p104_service_profile(const P104ServiceProfile& profile) {
const auto generation = p104_profile_generation(profile.profile);
if (!generation.has_value()) {
return Result<void>{{generation.error()}};
}
const auto driver_path = driver_for_profile(profile);
const auto lanes = p104_profile_lanes(profile.profile);
if (!lanes.has_value()) {
return Result<void>{{lanes.error()}};
}
if (g_service_stop.load() || g_method2_pause_requested.load()) {
return Result<void>{};
}
if (generation.get() == LinkGeneration::gen1) {
return apply_p104_width_phase(driver_path, lanes.get());
}
std::string method1_error;
const std::string active_profile_key = profile_key(profile);
const bool resume_monitor_only =
g_method2_fallback_active.load() &&
g_last_attempted_key == active_profile_key;
const bool method1_already_attempted =
g_method1_attempted_key == active_profile_key;
bool method1_passed =
method1_passed_profile_matches(active_profile_key);
if (detail::should_attempt_gen2_method1(method1_already_attempted)) {
g_method1_attempted_key = active_profile_key;
const auto method1 = apply_p104_service_profile_once(profile);
if (method1.has_value()) {
if (g_service_stop.load()) {
return Result<void>{};
}
const auto probe_target = resolve_p104_target_topology(driver_path);
if (probe_target.has_value()) {
P104HoldRequest probe{};
probe.driver_path = driver_path;
probe.gpu_bdf = probe_target.get().gpu_bdf;
probe.upstream_bdf = probe_target.get().upstream_bdf;
probe.allocations = probe_target.get().allocations;
const auto stable = p104_gen2_stable(probe, 6000, 500);
if (!stable.has_value()) {
method1_error = stable.error().message;
} else if (!stable.get()) {
method1_error = "Gen2 did not remain stable after Method 1";
} else {
method1_passed = true;
set_method1_passed_profile_key(active_profile_key);
}
} else {
method1_error = probe_target.error().message;
}
} else {
method1_error = method1.error().message;
}
} else {
method1_error = "Method 1 was already attempted for this profile";
}
if (g_service_stop.load() || g_method2_pause_requested.load()) {
return Result<void>{};
}
if (!method1_passed && !resume_monitor_only) {
const auto width_applied = prepare_p104_width_for_method2(lanes.get());
if (!width_applied.has_value()) {
auto error = width_applied.error();
error.message = detail::gen2_fallback_error(
method1_error, "width preparation", error.message);
return Result<void>{{std::move(error)}};
}
}
const auto target = resolve_p104_target_topology(driver_path);
if (!target.has_value()) {
return Result<void>{{target.error()}};
}
P104HoldRequest request{};
request.driver_path = driver_path;
request.gpu_bdf = target.get().gpu_bdf;
request.upstream_bdf = target.get().upstream_bdf;
request.allocations = target.get().allocations;
request.method1_passed = method1_passed;
request.resume_monitor_only = resume_monitor_only;
request.monitor_status = make_p104_monitor_status_callback(method1_passed);
request.progress = [](const char* step) {
const std::string_view progress(step);
if (progress == "method2-gen2-ready") {
set_last_profile_error("");
g_gen2_profile_ready.store(true);
} else if (progress == "method2-reapply-started") {
g_gen2_profile_ready.store(false);
}
};
g_method2_fallback_active.store(true);
request.stop_requested = [] {
return g_service_stop.load() || g_method2_pause_requested.load();
};
const auto held = hold_p104_gen2(request);
if (!held.has_value()) {
auto error = held.error();
error.message = detail::gen2_fallback_error(
method1_error, "reapply/hold", error.message);
return Result<void>{{std::move(error)}};
}
return held;
}
Result<P104Profile> detect_current_p104_profile() {
return detect_current_profile_for_driver(default_driver_path());
}
Result<void> apply_p104_width_phase(
const std::wstring& driver_path, std::uint8_t lanes) {
P104HardwareWriteGuard writer;
if (!writer.acquired()) {
return Result<void>{{writer.error()}};
}
const auto current = detect_current_profile_for_driver(driver_path);
if (!current.has_value()) {
return Result<void>{{current.error()}};
}
const auto current_generation = p104_profile_generation(current.get());
if (!current_generation.has_value()) {
return Result<void>{{current_generation.error()}};
}
const auto current_lanes = p104_profile_lanes(current.get());
if (!current_lanes.has_value()) {
return Result<void>{{current_lanes.error()}};
}
const auto transaction_generation =
p104_width_change_transaction_generation(
current_generation.get(), current_lanes.get(), lanes);
if (!transaction_generation.has_value()) {
return Result<void>{{transaction_generation.error()}};
}
auto request = unlock_request_for_driver(driver_path);
if (!request.has_value()) {
return Result<void>{{request.error()}};
}
request.get().target_lanes = lanes;
request.get().target_generation = transaction_generation.get();
request.get().width_only = true;
request.get().allow_blocked_journal_rebase = true;
const auto declaration = declaration_request_for_driver(driver_path);
if (!declaration.has_value()) {
return Result<void>{{declaration.error()}};
}
const auto declaration_status =
inspect_p104_declaration(declaration.get());
if (!declaration_status.has_value()) {
return Result<void>{{declaration_status.error()}};
}
if (!p104_width_target_supported(
declaration_status.get().upstream_link.link, lanes)) {
return Result<void>{{Error{
ErrorCode::unsupported,
"Requested x" + std::to_string(lanes) +
" exceeds the upstream bridge's reported maximum width"}}};
}
if (current_lanes.get() == lanes) {
const auto recovered = reconcile_p104_journal(request.get());
if (!recovered.has_value()) {
return recovered;
}
}
if (current_lanes.get() != lanes) {
if (detail::width_declaration_required(
declaration_status.get().gpu_link.link,
declaration_status.get().upstream_link.link,
lanes)) {
const auto declared = execute_p104_declaration(declaration.get(), lanes);
if (!declared.has_value()) {
return Result<void>{{declared.error()}};
}
}
const auto applied = execute_p104_unlock(request.get());
if (!applied.has_value()) {
return Result<void>{{applied.error()}};
}
const auto cleared = clear_transaction_journal(p104_journal_path);
if (!cleared.has_value()) {
return cleared;
}
}
const auto decorated = execute_p104_decorative_x16(declaration.get());
if (!decorated.has_value()) {
return Result<void>{{decorated.error()}};
}
return Result<void>{};
}
Result<void> apply_p104_width(std::uint8_t lanes) {
const auto current = detect_current_p104_profile();
if (!current.has_value()) {
return Result<void>{{current.error()}};
}
const auto current_generation = p104_profile_generation(current.get());
if (!current_generation.has_value()) {
return Result<void>{{current_generation.error()}};
}
auto saved_target_generation = LinkGeneration::unknown;
const auto saved_profile = load_p104_service_profile();
if (saved_profile.has_value()) {
const auto saved_generation =
p104_profile_generation(saved_profile.get().profile);
if (!saved_generation.has_value()) {
return Result<void>{{saved_generation.error()}};
}
saved_target_generation = saved_generation.get();
} else if (saved_profile.error().message != "No unlock profile is saved") {
return Result<void>{{saved_profile.error()}};
}
const auto profile_generation = p104_width_profile_generation(
current_generation.get(), saved_target_generation);
if (!profile_generation.has_value()) {
return Result<void>{{profile_generation.error()}};
}
const auto selected = make_p104_profile(profile_generation.get(), lanes);
if (!selected.has_value()) {
return Result<void>{{selected.error()}};
}
P104ServiceProfile profile{};
profile.profile = selected.get();
profile.driver_path = narrow_text(default_driver_path());
const auto applied = apply_p104_width_phase(default_driver_path(), lanes);
if (!applied.has_value()) {
return applied;
}
const auto saved = save_p104_service_profile(profile);
if (!saved.has_value()) {
return Result<void>{{saved.error()}};
}
return Result<void>{};
}
Result<void> prepare_p104_width_for_method2(std::uint8_t lanes) {
P104HardwareWriteGuard writer;
if (!writer.acquired()) {
return Result<void>{{writer.error()}};
}
const auto declaration =
declaration_request_for_driver(default_driver_path());
if (!declaration.has_value()) {
return Result<void>{{declaration.error()}};
}
auto request = unlock_request_for_driver(default_driver_path());
if (!request.has_value()) {
return Result<void>{{request.error()}};
}
const auto configure_width_request =
[&request, lanes](P104Profile current_profile) -> Result<void> {
const auto current_generation =
p104_profile_generation(current_profile);
if (!current_generation.has_value()) {
return Result<void>{{current_generation.error()}};
}
const auto current_lanes = p104_profile_lanes(current_profile);
if (!current_lanes.has_value()) {
return Result<void>{{current_lanes.error()}};
}
const auto width_target_generation =
p104_width_change_transaction_generation(
current_generation.get(), current_lanes.get(), lanes);
if (!width_target_generation.has_value()) {
return Result<void>{{width_target_generation.error()}};
}
request.get().target_lanes = lanes;
request.get().target_generation = width_target_generation.get();
request.get().gpu_link_control_2_width =
detail::gpu_link_control_2_write_width(true);
request.get().width_only = true;
request.get().allow_blocked_journal_rebase = true;
return Result<void>{};
};
const auto initial_profile =
detect_current_profile_for_driver(default_driver_path());
if (!initial_profile.has_value()) {
return Result<void>{{initial_profile.error()}};
}
auto configured = configure_width_request(initial_profile.get());
if (!configured.has_value()) {
return configured;
}
const auto recovered = reconcile_p104_journal(request.get());
if (!recovered.has_value()) {
return recovered;
}
const auto current_profile =
detect_current_profile_for_driver(default_driver_path());
if (!current_profile.has_value()) {
return Result<void>{{current_profile.error()}};
}
configured = configure_width_request(current_profile.get());
if (!configured.has_value()) {
return configured;
}
const auto status = inspect_p104_declaration(declaration.get());
if (!status.has_value()) {
return Result<void>{{status.error()}};
}
if (!detail::method2_width_target_supported(
status.get().gpu_link.link,
status.get().upstream_link.link,
lanes)) {
return Result<void>{{Error{
ErrorCode::unsupported,
"Method 2 target width x" + std::to_string(lanes) +
" exceeds the stable upstream link's reported maximum"}}};
}
if (detail::method2_width_already_satisfied(
status.get().gpu_link.link,
status.get().upstream_link.link,
lanes)) {
const auto decorated = execute_p104_decorative_x16(declaration.get());
if (!decorated.has_value()) {
return Result<void>{{decorated.error()}};
}
return Result<void>{};
}
if (detail::width_declaration_required(
status.get().gpu_link.link,
status.get().upstream_link.link,
lanes)) {
const auto declared = execute_p104_declaration(declaration.get(), lanes);
if (!declared.has_value()) {
return Result<void>{{declared.error()}};
}
}
const auto preview = inspect_p104_plan(request.get());
if (!preview.has_value()) {
return Result<void>{{preview.error()}};
}
switch (p104_plan_action(
preview.get().already_target, preview.get().target_reached)) {
case P104PlanAction::already_satisfied:
break;
case P104PlanAction::requested_target_unavailable:
return Result<void>{{Error{
ErrorCode::unsupported,
"Method 2 width preparation could not reach the requested negotiated width"}}};
case P104PlanAction::apply_transaction: {
const auto applied = execute_p104_unlock(request.get());
if (!applied.has_value()) {
return Result<void>{{applied.error()}};
}
break;
}
}
const auto cleared = clear_transaction_journal(p104_journal_path);
if (!cleared.has_value()) {
return cleared;
}
const auto decorated = execute_p104_decorative_x16(declaration.get());
if (!decorated.has_value()) {
return Result<void>{{decorated.error()}};
}
return Result<void>{};
}
Result<void> apply_p104_gen2_method1() {
P104HardwareWriteGuard writer;
if (!writer.acquired()) {
return Result<void>{{writer.error()}};
}
const auto recovery_request =
unlock_request_for_driver(default_driver_path());
if (!recovery_request.has_value()) {
return Result<void>{{recovery_request.error()}};
}
const auto recovered = reconcile_p104_journal(recovery_request.get());
if (!recovered.has_value()) {
return recovered;
}
const auto current = detect_current_p104_profile();
if (!current.has_value()) {
return Result<void>{{current.error()}};
}
const auto lanes = p104_profile_lanes(current.get());
if (!lanes.has_value()) {
return Result<void>{{lanes.error()}};
}
const auto selected = make_p104_profile(LinkGeneration::gen2, lanes.get());
if (!selected.has_value()) {
return Result<void>{{selected.error()}};
}
P104ServiceProfile profile{};
profile.profile = selected.get();
profile.driver_path = narrow_text(default_driver_path());
const auto saved = save_p104_service_profile(profile);
if (!saved.has_value()) {
return Result<void>{{saved.error()}};
}
return apply_p104_service_profile_once(profile);
}
Result<void> run_p2unlock_service() {
wchar_t service_name[] = L"P2UNLOCK";
SERVICE_TABLE_ENTRYW table[] = {
{service_name, service_main},
{nullptr, nullptr},
};
if (!StartServiceCtrlDispatcherW(table)) {
return Result<void>{{Error{
ErrorCode::service_error,
"StartServiceCtrlDispatcherW failed with Win32 error " +
std::to_string(GetLastError())}}};
}
return Result<void>{};
}
}
namespace {
const wchar_t p104_journal_path[] = L"C:\\ProgramData\\P2UNLOCK\\p104.state";
const wchar_t method2_worker_mutex_name[] = L"Local\\P2UNLOCK.Method2Worker";
const wchar_t method2_worker_stop_name[] = L"Local\\P2UNLOCK.Method2Stop";
const wchar_t method2_worker_ready_name[] = L"Local\\P2UNLOCK.Method2Ready";
const wchar_t method2_worker_gen2_ready_name[] =
L"Local\\P2UNLOCK.Method2Gen2Ready";
constexpr DWORD kMethod2WorkerStopTimeoutMs = 90000;
constexpr DWORD kMethod2WorkerStartupTimeoutMs = 120000;
constexpr DWORD kMethod2Gen2VerificationTimeoutMs = 30000;
bool g_action_verification_pending = false;
bool g_method2_gen2_confirmed = false;
bool g_action_progress_shown = false;
p2unlock::cli::Gen2Method g_gen2_method =
p2unlock::cli::Gen2Method::unknown;
bool stop_method2_worker();
bool method2_worker_running();
int start_method2_worker(
bool verify_gen2 = false,
bool method1_passed = false,
bool resume_monitor_only = false);
int run_method2_worker(bool method1_passed, bool resume_monitor_only);
bool ensure_method2_service_stopped();
int run_method2();
int run_status();
int print_method2_runtime_status();
bool build_hold_request(
pseries::platform::P104HoldRequest& request,
std::uint32_t duration_ms);
#include "cli/common.inc"
#include "cli/status.inc"
#include "cli/bandwidth.inc"
#include "cli/width.inc"
#include "cli/gen2.inc"
#include "cli/install.inc"
#include "cli/tui.inc"
}
int p2unlock_dispatch(int argc, wchar_t* argv[]) {
if (argc == 2 && std::wstring_view(argv[1]) == L"--service") {
const auto result = pseries::platform::run_p2unlock_service();
if (!result.has_value()) {
std::cerr << result.error().message << '\n';
return 1;
}
return 0;
}
if (argc >= 2 && argc <= 4 &&
std::wstring_view(argv[1]) == L"--method2-worker") {
bool method1_passed = false;
bool resume_monitor_only = false;
for (int index = 2; index < argc; ++index) {
const std::wstring_view argument(argv[index]);
if (argument == L"--method1-passed" && !method1_passed) {
method1_passed = true;
} else if (argument == L"--resume-monitor-only" && !resume_monitor_only) {
resume_monitor_only = true;
} else {
return 2;
}
}
return run_method2_worker(method1_passed, resume_monitor_only);
}
if (argc == 2 && std::wstring_view(argv[1]) == L"--bw-worker") {
return run_bandwidth_worker();
}
if (argc == 1) {
if (const int status = warn_if_not_elevated(); status != 0) {
return status;
}
return run_tui();
}
if (argc == 2 &&
(std::wstring_view(argv[1]) == L"help" ||
std::wstring_view(argv[1]) == L"--help" ||
std::wstring_view(argv[1]) == L"-h")) {
print_help();
return 0;
}
const std::wstring_view command(argv[1]);
const bool known_command =
(command == L"install" && argc == 2) ||
(command == L"uninstall" && argc == 2) ||
(command == L"bw" && argc == 2) ||
(command == L"status" && argc == 2) ||
(command == L"width" && argc == 3) ||
(command == L"gen" && argc == 3);
if (!known_command) {
std::wcerr << L"Unknown command. Run P2UNLOCK.exe help or --help.\n";
return 2;
}
if (const int status = warn_if_not_elevated(); status != 0) {
return status;
}
if (command == L"install" && argc == 2) {
return run_install();
}
if (command == L"uninstall" && argc == 2) {
return run_uninstall();
}
if (command == L"bw" && argc == 2) {
return run_bandwidth();
}
if (command == L"status" && argc == 2) {
return run_status();
}
if (command == L"width" && argc == 3) {
return run_width(narrow_text(argv[2]));
}
if (command == L"gen" && argc == 3) {
return run_gen(narrow_text(argv[2]));
}
return 2;
}
#endif
