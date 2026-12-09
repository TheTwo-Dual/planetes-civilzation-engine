// ============================================================
// NarrativeSystem.h - external narrative template dictionary
// ============================================================
#ifndef CIVILIZATION_NARRATIVE_SYSTEM_H
#define CIVILIZATION_NARRATIVE_SYSTEM_H

#include <map>
#include <string>

namespace NarrativeTranslator {

// Load key=value templates from a file. Missing files are tolerated.
void load_narrative_file(const std::string& path = "data/narrative.txt");

// Look up a template and replace {placeholders} with args.
// Returns "An event happened." when the key is absent or the file cannot load.
std::string get_narrative(const std::string& key,
                          const std::map<std::string, std::string>& args = {});

}  // namespace NarrativeTranslator

#endif  // CIVILIZATION_NARRATIVE_SYSTEM_H
