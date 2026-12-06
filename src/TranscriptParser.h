#ifndef TRANSCRIPT_PARSER_H
#define TRANSCRIPT_PARSER_H

#include "../modules/MyString.h"
#include "../modules/DynamicArray.h"
#include "../modules/DoublyLinkedList.h"
#include "../modules/HashTable.h"
#include "../modules/Trie.h"
#include "../modules/Graph.h"

// ============================================================================
// TranscriptParser.h — Zero-STL Corpus, Role Registry & Preset Config Loader
// Reads data/stopwords.txt, data/team_roles.txt, data/manifest.txt,
// data/transcripts/*.txt, and data/test_queries.txt manually.
// ============================================================================

struct PresetQuery {
    MyString category;
    MyString label;
    MyString teamFilter;
    MyString query;

    PresetQuery() : category(""), label(""), teamFilter("ALL"), query("") {}
    PresetQuery(const MyString& cat, const MyString& lbl,
                const MyString& team, const MyString& q)
        : category(cat), label(lbl), teamFilter(team), query(q) {}
};

struct TeamRoleEntry {
    MyString teamId;
    MyString speaker;
    MyString role;

    TeamRoleEntry() : teamId(""), speaker(""), role("") {}
    TeamRoleEntry(const MyString& t, const MyString& s, const MyString& r)
        : teamId(t), speaker(s), role(r) {}
};

struct CorpusStats {
    int totalMeetings;
    int totalTurns;
    int totalWords;
    int uniqueVocab;
    int hashCollisions;
    int graphEdges;
    double parseTimeMs;
    double graphBuildMs;

    CorpusStats()
        : totalMeetings(0),
          totalTurns(0),
          totalWords(0),
          uniqueVocab(0),
          hashCollisions(0),
          graphEdges(0),
          parseTimeMs(0.0),
          graphBuildMs(0.0) {}
};

class TranscriptParser {
public:
    static bool loadStopwords(const MyString& path, StopwordSet& outStopwords);

    static bool loadTeamRoles(const MyString& path,
                              DynamicArray<TeamRoleEntry>& outRoles);

    static bool loadPresetQueries(const MyString& path,
                                  DynamicArray<PresetQuery>& outPresets);

    static bool ingestCorpus(const MyString& manifestPath,
                             const MyString& transcriptsDir,
                             const StopwordSet& stopwords,
                             const DynamicArray<TeamRoleEntry>& canonicalRoles,
                             DoublyLinkedList& outTurns,
                             DynamicArray<TurnNode*>& outTurnLookup,
                             InvertedIndex& outIndex,
                             TeamIndexTable& outTeamTable,
                             Trie& outTrie,
                             WeightedGraph& outGraph,
                             DynamicArray<MyString>& outTeams,
                             CorpusStats& outStats);
};

#endif // TRANSCRIPT_PARSER_H
