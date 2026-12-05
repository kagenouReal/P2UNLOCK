#pragma once

namespace pseries::platform::detail {

template<typename TryCreate>
auto create_service_with_collision_retry(
TryCreate&& try_create,
unsigned long collision_error,
unsigned int max_attempts) -> decltype(try_create()) {
using AttemptResult = decltype(try_create());
AttemptResult result{};
for (unsigned int attempt = 0; attempt < max_attempts; ++attempt) {
result = try_create();
if (static_cast<bool>(result.first) ||
result.second != collision_error) {
return result;
}
}
return result;
}

}
