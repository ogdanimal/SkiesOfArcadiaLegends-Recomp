// What a log has to say about its run before anyone compares it with another: the commit this program was built from, and
// the switches it really got. On 2026-12-29 a run of the new build was taken for one of the old, and Android runs with
// switches the program never saw were taken for proof. tools/check-runs.py reads these lines.
#include <algorithm>
#include <cstdlib>
#include <string>
#include <vector>

#include "build_id.h"
#include "host.h"

#if !defined(_WIN32)
extern char** environ;
#endif

namespace host
{
void LogRunId()
{
  Log("[run] build %s\n", SKIES_BUILD_ID);
#if defined(_WIN32)
  char** env = _environ;
#else
  char** env = environ;
#endif
  std::vector<std::string> switches;
  for (; env && *env; ++env)
  {
    std::string s = *env;
    if (!s.starts_with("SKIES_") && !s.starts_with("AURORA_") && !s.starts_with("DOL_"))
      continue;
    if (s.size() > 160)
      s = s.substr(0, 157) + "...";
    std::replace_if(s.begin(), s.end(), [](unsigned char c) { return c < 32; }, ' ');
    switches.push_back(std::move(s));
  }
  std::sort(switches.begin(), switches.end());
  for (const std::string& s : switches)
    Log("[run] switch %s\n", s.c_str());
  Log("[run] switches: %u\n", static_cast<unsigned>(switches.size()));
}
}  // namespace host
