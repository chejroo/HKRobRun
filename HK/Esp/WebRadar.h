#pragma once
#include <string>
#include <string_view>

namespace WebRadar {

void Init();
bool Start(int port = 8888);
void Stop();
bool IsRunning();
int GetPort();
bool RequiresPassword();
bool SetPasswordRequired(bool required);
inline constexpr std::size_t MaxPasswordLength = 64;
enum class PasswordSaveResult { Saved, Invalid, Failed };
std::string GetPassword();
PasswordSaveResult SetPassword(std::string_view password);
bool RandomizePassword();
int RequestedWorkbenchRange();
std::string GetUrl();
void OpenInBrowser();

} // namespace WebRadar
