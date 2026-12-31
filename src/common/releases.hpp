#pragma once
// Where OX62's downloads are: the GitHub releases of the repository it was built from.
#include <string>

namespace ox {
// The address of a file in a release, like release_file("stations", "stations.db"). Empty when the build
// didn't say which repository: cmake -DOX62_REPOSITORY=owner/name, or GITHUB_REPOSITORY, as GitHub's own
// builds have it.
std::string release_file(const std::string& release, const std::string& file);
// What GitHub says about the newest releases, as JSON. Empty likewise.
std::string release_list();
}  // namespace ox
