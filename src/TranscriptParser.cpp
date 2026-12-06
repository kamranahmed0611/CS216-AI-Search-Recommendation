#include "TranscriptParser.h"
#include "SystemUtils.h"
#include "../modules/BM25Ranker.h"
#include "../modules/Heap.h"
#include <fstream>
#include <ctime>

// ============================================================================
// TranscriptParser.cpp — Character-Level Corpus & Configuration Loader
// ----------------------------------------------------------------------------
// Parses data/stopwords.txt, data/team_roles.txt, data/test_queries.txt, and
// all 138 AMI transcripts (HH:MM:SS Speaker X) into interconnected manual
// linear and non-linear data structures with zero STL usage.
// ============================================================================

namespace {

// Recognizes turn headers formatted strictly as "HH:MM:SS Speaker X".
bool isTurnHeaderLine(const MyString& line, MyString& outTime, MyString& outSpeaker) {
    if (line.length() < 11) return false;
    if (!myIsDigit(line[0]) || !myIsDigit(line[1]) || line[2] != ':' ||
        !myIsDigit(line[3]) || !myIsDigit(line[4]) || line[5] != ':' ||
        !myIsDigit(line[6]) || !myIsDigit(line[7]) || line[8] != ' ') {
        return false;
    }
    outTime = line.substr(0, 8);
    outSpeaker = line.substr(9, line.length() - 9).trim();
    return !outSpeaker.isEmpty();
}

void parseMeetingIdParts(const MyString& filename, MyString& outMeetingId,
                         MyString& outTeamId, char& outStage) {
    MyString base = filename.trim();
    int dotPos = base.find(".txt", true);
    if (dotPos > 0) {
        base = base.substr(0, dotPos);
    }
    outMeetingId = base;
    if (base.length() >= 2) {
        char last = myToLowerChar(base[base.length() - 1]);
        if (last >= 'a' && last <= 'd') {
            outStage = last;
            outTeamId = base.substr(0, base.length() - 1);
            return;
        }
    }
    outStage = 'a';
    outTeamId = base;
}

MyString lookupRole(const DynamicArray<TeamRoleEntry>& roles,
                    const MyString& teamId,
                    const MyString& speaker) {
    for (int i = 0; i < roles.size(); ++i) {
        if (roles[i].teamId.equalsIgnoreCase(teamId) &&
            roles[i].speaker.equalsIgnoreCase(speaker)) {
            return roles[i].role;
        }
    }
    return MyString("");
}

void setOrUpdateRole(DynamicArray<TeamRoleEntry>& roles,
                     const MyString& teamId,
                     const MyString& speaker,
                     const MyString& role) {
    for (int i = 0; i < roles.size(); ++i) {
        if (roles[i].teamId.equalsIgnoreCase(teamId) &&
            roles[i].speaker.equalsIgnoreCase(speaker)) {
            return;
        }
    }
    roles.pushBack(TeamRoleEntry(teamId, speaker, role));
}

MyString inferRoleFromUtterance(const MyString& text) {
    if (text.containsIgnoreCase("project manager")) return MyString("Project Manager");
    if (text.containsIgnoreCase("industrial designer")) return MyString("Industrial Designer");
    if (text.containsIgnoreCase("user interface")) return MyString("User Interface Designer");
    if (text.containsIgnoreCase("marketing expert") ||
        text.containsIgnoreCase("our marketing")) {
        return MyString("Marketing Expert");
    }
    return MyString("");
}

} // namespace

bool TranscriptParser::loadStopwords(const MyString& path, StopwordSet& outStopwords) {
    std::ifstream in(path.c_str());
    if (!in.is_open()) return false;

    MyString line;
    while (SysUtil::readStreamLine(in, line)) {
        MyString w = line.trim().toLower();
        if (!w.isEmpty() && w[0] != '#') {
            outStopwords.insert(w);
        }
    }
    return true;
}

bool TranscriptParser::loadTeamRoles(const MyString& path,
                                     DynamicArray<TeamRoleEntry>& outRoles) {
    outRoles.clear();
    std::ifstream in(path.c_str());
    if (!in.is_open()) return false;

    MyString line;
    while (SysUtil::readStreamLine(in, line)) {
        MyString trimmed = line.trim();
        if (trimmed.isEmpty() || trimmed[0] == '#') continue;

        int p1 = -1, p2 = -1;
        for (int i = 0; i < trimmed.length(); ++i) {
            if (trimmed[i] == '|') {
                if (p1 < 0) p1 = i;
                else if (p2 < 0) { p2 = i; break; }
            }
        }
        if (p1 > 0 && p2 > p1) {
            MyString team = trimmed.substr(0, p1).trim();
            MyString spk = trimmed.substr(p1 + 1, p2 - p1 - 1).trim();
            MyString role = trimmed.substr(p2 + 1, trimmed.length() - p2 - 1).trim();
            if (!team.isEmpty() && !spk.isEmpty() && !role.isEmpty()) {
                outRoles.pushBack(TeamRoleEntry(team, spk, role));
            }
        }
    }
    return true;
}

bool TranscriptParser::loadPresetQueries(const MyString& path,
                                         DynamicArray<PresetQuery>& outPresets) {
    outPresets.clear();
    std::ifstream in(path.c_str());
    if (!in.is_open()) return false;

    MyString line;
    while (SysUtil::readStreamLine(in, line)) {
        MyString trimmed = line.trim();
        if (trimmed.isEmpty() || trimmed[0] == '#') continue;

        int pipes[4] = { -1, -1, -1, -1 };
        int pipeCount = 0;
        for (int i = 0; i < trimmed.length() && pipeCount < 4; ++i) {
            if (trimmed[i] == '|') {
                pipes[pipeCount++] = i;
            }
        }
        if (pipeCount >= 3) {
            // 4-column format: CATEGORY|TITLE|TEAM|QUERY
            MyString cat = trimmed.substr(0, pipes[0]).trim();
            MyString lbl = trimmed.substr(pipes[0] + 1, pipes[1] - pipes[0] - 1).trim();
            MyString team = trimmed.substr(pipes[1] + 1, pipes[2] - pipes[1] - 1).trim();
            MyString q = trimmed.substr(pipes[2] + 1, trimmed.length() - pipes[2] - 1).trim();
            if (!lbl.isEmpty() && !q.isEmpty()) {
                outPresets.pushBack(PresetQuery(cat, lbl, team, q));
            }
        } else if (pipeCount == 2) {
            // Compact 3-column format: TITLE|TEAM|QUERY
            MyString lbl = trimmed.substr(0, pipes[0]).trim();
            MyString team = trimmed.substr(pipes[0] + 1, pipes[1] - pipes[0] - 1).trim();
            MyString q = trimmed.substr(pipes[1] + 1, trimmed.length() - pipes[1] - 1).trim();
            if (!lbl.isEmpty() && !q.isEmpty()) {
                outPresets.pushBack(PresetQuery(MyString("BENCHMARK QUERY"), lbl, team, q));
            }
        }
    }
    return true;
}

bool TranscriptParser::ingestCorpus(const MyString& manifestPath,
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
                                    CorpusStats& outStats) {
    std::clock_t t0 = std::clock();

    outTurns.clear();
    outTurnLookup.clear();
    outIndex.clear();
    outTeamTable.clear();
    outTrie.clear();
    outGraph.clear();
    outTeams.clear();
    outStats = CorpusStats();

    std::ifstream manifest(manifestPath.c_str());
    if (!manifest.is_open()) return false;

    DynamicArray<MyString> filenames(150);
    MyString line;
    while (SysUtil::readStreamLine(manifest, line)) {
        MyString f = line.trim();
        if (!f.isEmpty()) filenames.pushBack(f);
    }
    manifest.close();

    if (filenames.isEmpty()) return false;

    DynamicArray<TeamRoleEntry> roleTable(canonicalRoles);
    outTurnLookup.reserve(50000);
    DynamicArray<MyString> tokens(64);

    for (int fIdx = 0; fIdx < filenames.size(); ++fIdx) {
        MyString meetingId, teamId;
        char stage = 'a';
        parseMeetingIdParts(filenames[fIdx], meetingId, teamId, stage);

        if (!outTeams.contains(teamId)) {
            outTeams.pushBack(teamId);
        }
        outTeamTable.registerMeetingStage(teamId, stage);
        int meetingIdx = outGraph.addMeeting(meetingId, teamId, stage);

        MyString fullPath(transcriptsDir);
        if (!fullPath.isEmpty() && fullPath[fullPath.length() - 1] != '/' &&
            fullPath[fullPath.length() - 1] != '\\') {
            fullPath.pushBack('/');
        }
        fullPath.append(filenames[fIdx]);

        std::ifstream fin(fullPath.c_str());
        if (!fin.is_open()) continue;

        bool hasPending = false;
        MyString curTime, curSpeaker, curText;

        auto flushTurn = [&]() {
            if (!hasPending) return;
            MyString cleanText = curText.trim();
            if (cleanText.isEmpty()) {
                hasPending = false;
                return;
            }
            tokenizeWords(cleanText, tokens);
            int wCount = tokens.size();
            outStats.totalWords += wCount;

            MyString role = lookupRole(roleTable, teamId, curSpeaker);
            if (role.isEmpty() && stage == 'a') {
                MyString inferred = inferRoleFromUtterance(cleanText);
                if (!inferred.isEmpty()) {
                    setOrUpdateRole(roleTable, teamId, curSpeaker, inferred);
                    role = inferred;
                }
            }
            if (role.isEmpty()) role = MyString("Team Member");

            TurnNode* node = outTurns.appendTurn(
                meetingIdx, meetingId, teamId, stage,
                curTime, curSpeaker, cleanText, wCount, role
            );
            outTurnLookup.pushBack(node);
            outTeamTable.addTurn(node);
            outGraph.incrementMeetingTurns(meetingIdx);

            for (int t = 0; t < tokens.size(); ++t) {
                const MyString& tok = tokens[t];
                if (tok.length() < 2) continue;
                if (stopwords.contains(tok)) continue;
                outIndex.addOccurrence(tok, node);
                outTeamTable.addTermOccurrence(teamId, tok, node);
                outTrie.insert(tok, 1);

                MyString stem = myStemToken(tok);
                if (!stem.equals(tok) && stem.length() >= 3 && !stopwords.contains(stem)) {
                    outIndex.addOccurrence(stem, node);
                    outTeamTable.addTermOccurrence(teamId, stem, node);
                }
            }
            hasPending = false;
            curText.clear();
        };

        while (SysUtil::readStreamLine(fin, line)) {
            MyString ts, spk;
            if (isTurnHeaderLine(line, ts, spk)) {
                flushTurn();
                curTime = ts;
                curSpeaker = spk;
                curText.clear();
                hasPending = true;
            } else if (hasPending) {
                MyString trimmed = line.trim();
                if (!trimmed.isEmpty()) {
                    if (!curText.isEmpty()) curText.pushBack(' ');
                    curText.append(trimmed);
                }
            }
        }
        flushTurn();
        fin.close();
    }

    // Backfill any speakerRole inferred later in stage 'a' onto turns of that team
    for (int i = 0; i < outTurnLookup.size(); ++i) {
        TurnNode* tn = outTurnLookup[i];
        if (tn && tn->speakerRole.equals("Team Member")) {
            MyString resolved = lookupRole(roleTable, tn->teamId, tn->speaker);
            if (!resolved.isEmpty()) {
                tn->speakerRole = resolved;
            }
        }
    }

    manualHeapSortAsc(outTeams);

    std::clock_t t1 = std::clock();
    outStats.parseTimeMs = 1000.0 * static_cast<double>(t1 - t0) / CLOCKS_PER_SEC;

    std::clock_t g0 = std::clock();
    outGraph.buildSemanticEdges(outIndex, outTurns.size(), 6);
    std::clock_t g1 = std::clock();

    outStats.graphBuildMs = 1000.0 * static_cast<double>(g1 - g0) / CLOCKS_PER_SEC;
    outStats.totalMeetings = outGraph.getNodeCount();
    outStats.totalTurns = outTurns.size();
    outStats.uniqueVocab = outTrie.getUniqueWordCount();
    outStats.hashCollisions = outIndex.getCollisionCount();
    outStats.graphEdges = outGraph.getEdgeCount();

    return outTurns.size() > 0;
}
