#include "repository.h"
#include <stdexcept>
#include <ctime>
#include <cctype>
#include <set>
#include <functional>
#include <algorithm>

static std::vector<std::string> mergeFileLines(
    const std::vector<std::string>& base,
    const std::vector<std::string>& ours,
    const std::vector<std::string>& theirs,
    const std::string& branchName,
    bool& hasConflict) {
    hasConflict = false;
    if (ours == theirs) return ours;
    if (ours == base) return theirs;
    if (theirs == base) return ours;

    if (ours.size() == base.size() && theirs.size() == base.size()) {
        std::vector<std::string> result;
        for (size_t i = 0; i < base.size(); i++) {
            if (ours[i] == theirs[i]) {
                result.push_back(ours[i]);
            } else if (ours[i] == base[i]) {
                result.push_back(theirs[i]);
            } else if (theirs[i] == base[i]) {
                result.push_back(ours[i]);
            } else {
                result.push_back("<<<<<<< HEAD");
                result.push_back(ours[i]);
                result.push_back("=======");
                result.push_back(theirs[i]);
                result.push_back(">>>>>>> " + branchName);
                hasConflict = true;
            }
        }
        return result;
    }

    hasConflict = true;
    std::vector<std::string> result;
    result.push_back("<<<<<<< HEAD");
    for (const auto& l : ours) result.push_back(l);
    result.push_back("=======");
    for (const auto& l : theirs) result.push_back(l);
    result.push_back(">>>>>>> " + branchName);
    return result;
}

Repository::Repository(Directory* rootDir)
    : rootDir(rootDir), currentBranch("main"), headCommit(0) {
    branches["main"] = 0;
}

Directory* Repository::getRootDir() const { return rootDir; }
const std::string& Repository::getCurrentBranch() const { return currentBranch; }
bool Repository::isDetached() const { return currentBranch.empty(); }
int Repository::getHeadCommit() const { return headCommit; }
int Repository::getCommitCount() const { return static_cast<int>(commits.size()); }
const Snapshot& Repository::getStaging() const {
    return staging;
}

const Snapshot& Repository::lastCommitSnapshot() const {
    static const Snapshot empty;
    if (headCommit == 0) {
        return empty;
    }
    return commits[headCommit - 1]->getSnapshot();
}

std::string Repository::relativePath(Directory* dir, const std::string& fileName) const {
    std::string full = dir->getPath();
    std::string rootPath = rootDir->getPath();
    std::string rel;
    if (full.size() > rootPath.size()) {
        rel = full.substr(rootPath.size());
        if (rel[0] == '/') {
            rel = rel.substr(1);
        }
    }
    if (rel.empty()) {
        return fileName;
    }
    return rel + "/" + fileName;
}

void Repository::collectFiles(Directory* dir, Snapshot& out) const {
    for (const auto& name : dir->list()) {
        File* f = dir->getFile(name);
        if (f != nullptr) {
            out[relativePath(dir, name)] = f->getLines();
        } else {
            collectFiles(dir->getSubdir(name), out);
        }
    }
}

void Repository::add(const std::string& fileName, Directory* currentDir) {
    std::string path = relativePath(currentDir, fileName);
    File* f = currentDir->getFile(fileName);
    if (f != nullptr) {
        staging[path] = f->getLines();
    } else if (staging.count(path) > 0) {
        staging.erase(path);  
    } else {
        throw std::runtime_error("pathspec '" + fileName + "' did not match any files");
    }
    conflictedFiles.erase(path);
}

void Repository::addAll(Directory* currentDir) {
    Snapshot working;
    collectFiles(currentDir, working);

    std::string prefix = relativePath(currentDir, "");

    for (const auto& pair : working) {
    staging[pair.first] = pair.second;
    conflictedFiles.erase(pair.first);
}
    std::vector<std::string> toErase;
    for (const auto& pair : staging) {
        bool inScope = prefix.empty() || pair.first.rfind(prefix, 0) == 0;
        if (inScope && working.count(pair.first) == 0) {
            toErase.push_back(pair.first);
        }
    }
    for (const auto& p : toErase) {
    staging.erase(p);
    conflictedFiles.erase(p);
}
}

void Repository::reset(const std::string& fileName, Directory* currentDir) {
    std::string path = relativePath(currentDir, fileName);
    const Snapshot& last = lastCommitSnapshot();
    auto it = last.find(path);
    if (it != last.end()) {
        staging[path] = it->second;
    } else {
        staging.erase(path);
    }

    
}

std::string Repository::currentTime() const {
    std::time_t t = std::time(nullptr);
    char buf[32];
    std::strftime(buf, sizeof(buf), "%Y-%m-%d %H:%M:%S", std::localtime(&t));
    return std::string(buf);
}

std::string Repository::commit(const std::string& message, const User& user) {
    if (!user.isConfigured()) {
        throw std::runtime_error("Please configure user.name and user.email first");
    }
    if (isDetached()) {
        throw std::runtime_error("Cannot commit in detached HEAD state");
    }
if (mergeInProgress) {
    if (!conflictedFiles.empty()) {
        throw std::runtime_error("Committing is not possible because you have unmerged files.");
    }
    int newId = static_cast<int>(commits.size()) + 1;
    std::vector<int> parents;
    parents.push_back(headCommit);
    parents.push_back(mergeTarget);
    commits.push_back(std::make_unique<Commit>(
        newId, parents, message, user.getName(), user.getEmail(),
        currentTime(), staging));
    headCommit = newId;
    branches[currentBranch] = newId;
    mergeInProgress = false;
    mergeTarget = 0;
    return "[" + currentBranch + " " + std::to_string(newId) + "] " + message;
}
    const Snapshot& last = lastCommitSnapshot();
    if (staging == last) {
        Snapshot working;
        collectFiles(rootDir, working);
        if (working == staging) {
            return "nothing to commit, working tree clean";
        }
        return "no changes added to commit";
    }

    int newId = static_cast<int>(commits.size()) + 1;
    std::vector<int> parents;
    if (headCommit != 0) {
        parents.push_back(headCommit);
    }
    commits.push_back(std::make_unique<Commit>(
        newId, parents, message, user.getName(), user.getEmail(),
        currentTime(), staging));

    headCommit = newId;
    branches[currentBranch] = newId;

    return "[" + currentBranch + " " + std::to_string(newId) + "] " + message;
}
std::string Repository::status() const {
    std::string out;
    if (isDetached()) {
        out += "HEAD detached at " + std::to_string(headCommit) + "\n";
    } else {
        out += "On branch " + currentBranch + "\n";
    }

    if (mergeInProgress) {
        if (!conflictedFiles.empty()) {
            out += "You have unmerged paths.\n";
        } else {
            out += "All conflicts fixed but you are still merging.\n";
        }
    }

    const Snapshot& last = lastCommitSnapshot();
    Snapshot working;
    collectFiles(rootDir, working);

    std::string unmerged;
    if (!conflictedFiles.empty()) {
        unmerged = "Unmerged paths:\n";
        for (const auto& f : conflictedFiles) {
            unmerged += "    both modified:   " + f + "\n";
        }
    }

    std::string staged;
    for (const auto& pair : staging) {
        if (conflictedFiles.count(pair.first)) continue;
        auto it = last.find(pair.first);
        if (it == last.end()) {
            staged += "    new file: " + pair.first + "\n";
        } else if (it->second != pair.second) {
            staged += "    modified: " + pair.first + "\n";
        }
    }
    for (const auto& pair : last) {
        if (conflictedFiles.count(pair.first)) continue;
        if (staging.count(pair.first) == 0) {
            staged += "    deleted: " + pair.first + "\n";
        }
    }

    std::string modified;
    for (const auto& pair : staging) {
        if (conflictedFiles.count(pair.first)) continue;
        auto it = working.find(pair.first);
        if (it == working.end()) {
            modified += "    deleted: " + pair.first + "\n";
        } else if (it->second != pair.second) {
            modified += "    modified: " + pair.first + "\n";
        }
    }

    std::string untracked;
    for (const auto& pair : working) {
        if (conflictedFiles.count(pair.first)) continue;
        if (staging.count(pair.first) == 0) {
            untracked += "    " + pair.first + "\n";
        }
    }

    bool any = !unmerged.empty() || !staged.empty() || !modified.empty() || !untracked.empty();
    if (!any) {
        out += "nothing to commit, working tree clean\n";
        return out;
    }
    if (!unmerged.empty()) {
        out += "\n" + unmerged;
    }
    if (!staged.empty()) {
        out += "Staged changes:\n" + staged;
    }
    if (!modified.empty()) {
        out += "Modified (not staged):\n" + modified;
    }
    if (!untracked.empty()) {
        out += "Untracked files:\n" + untracked;
    }
    return out;
}
std::string Repository::log() const {
    if (headCommit == 0) {
        throw std::runtime_error("No commits yet");
    }

    std::set<int, std::greater<int>> visited;
    std::vector<int> stack;
    stack.push_back(headCommit);
    while (!stack.empty()) {
        int id = stack.back();
        stack.pop_back();
        if (id == 0 || visited.count(id)) continue;
        visited.insert(id);
        for (int p : commits[id - 1]->getParents()) {
            stack.push_back(p);
        }
    }

    std::string out;
    bool first = true;
    for (int id : visited) {
        const Commit& c = *commits[id - 1];
        if (!first) out += "\n";
        first = false;
        out += "commit " + std::to_string(c.getId()) + "\n";
        out += "Author: " + c.getAuthorName() + " <" + c.getAuthorEmail() + ">\n";
        out += "Date: " + c.getTimestamp() + "\n";
        out += "    " + c.getMessage() + "\n";
    }
    return out;
}

std::string Repository::branchList() const {
    std::string out;
    for (const auto& pair : branches) {
        if (pair.first == currentBranch) {
            out += "* ";
        } else {
            out += "  ";
        }
        out += pair.first + "\n";
    }
    return out;
}

void Repository::createBranch(const std::string&name) {
    if (headCommit ==0) throw std::runtime_error("No commits yet");
    if(branches.count(name) >0) throw std::runtime_error("Branch already exists");
    bool digits = true ;
    for (char c : name ) if (!isdigit((unsigned char)c)) digits = false;
if(digits) throw std::runtime_error("Invalid branch name");
branches[name] = headCommit;
}
void Repository::deleteBranch(const std::string& name){
    if(branches.count(name) == 0){
        throw std::runtime_error("Branch '" + name + "' not found");

    }
    if (name == currentBranch){
        throw std::runtime_error("Cannot delete branch '" + name + "' (currently on it)");

    }
    branches.erase(name);
}
void Repository::applySnapshot(Directory* dir, const Snapshot& snap) {
    // 1. پاک کردن همهٔ فایل‌های فعلی workspace
    std::vector<std::string> toRemove;
    for (const auto& name : dir->list()) {
        if (dir->getFile(name) != nullptr) {
            toRemove.push_back(name);
        }
    }
    for (const auto& name : toRemove) {
        dir->removeFile(name);
    }

    // 2. ساخت فایل‌ها از snapshot
    for (const auto& pair : snap) {
        std::string rel = pair.first;
        Directory* cur = rootDir;

        // پیمایش مسیر
        size_t pos = 0;
        while (true) {
            size_t next = rel.find('/', pos);
            if (next == std::string::npos) break;
            std::string part = rel.substr(pos, next - pos);
            if (part.empty()) { pos = next + 1; continue; }
            if (!cur->hasSubdir(part)) cur->createSubdir(part);
            cur = cur->getSubdir(part);
            pos = next + 1;
        }

        // نام فایل
        std::string fileName = rel.substr(pos);
        if (fileName.empty()) continue;

        File* f = cur->hasFile(fileName) ? cur->getFile(fileName) : cur->createFile(fileName);
        f->setLines(pair.second);
    }
}
void Repository::checkoutBranch(const std::string& name) {
    if (branches.count(name) == 0) {
        throw std::runtime_error("Branch '" + name + "' not found");
    }
    if (name == currentBranch) {
        throw std::runtime_error("Already on '" + name + "'");
    }
    currentBranch = name;
    headCommit = branches[name];
    applySnapshot(rootDir, lastCommitSnapshot());
staging = lastCommitSnapshot();
}
void Repository::checkoutCommit(int id) {
    if (id < 1 || id > static_cast<int>(commits.size())) {
        throw std::runtime_error("Commit " + std::to_string(id) + " not found");
    }
    currentBranch = "";
    headCommit = id;
    applySnapshot(rootDir, lastCommitSnapshot());
staging = lastCommitSnapshot();
}
void Repository::appendFileDiff(std::string& out, const std::string& path,
                                 const std::vector<std::string>& oldLines,
                                 const std::vector<std::string>& newLines) const {
    out += "diff --git a/" + path + " b/" + path + "\n";
    out += "--- a/" + path + "\n";
    out += "+++ b/" + path + "\n";

    int n = static_cast<int>(oldLines.size());
    int m = static_cast<int>(newLines.size());
    std::vector<std::vector<int>> dp(n + 1, std::vector<int>(m + 1, 0));
    for (int i = 1; i <= n; i++)
        for (int j = 1; j <= m; j++)
            if (oldLines[i-1] == newLines[j-1]) dp[i][j] = dp[i-1][j-1] + 1;
            else dp[i][j] = std::max(dp[i-1][j], dp[i][j-1]);

    std::vector<std::string> lines;
    int i = n, j = m;
    while (i > 0 && j > 0) {
        if (oldLines[i-1] == newLines[j-1]) { lines.push_back(" " + oldLines[i-1]); i--; j--; }
        else if (dp[i-1][j] >= dp[i][j-1]) { lines.push_back("-" + oldLines[i-1]); i--; }
        else { lines.push_back("+" + newLines[j-1]); j--; }
    }
    while (i > 0) { lines.push_back("-" + oldLines[i-1]); i--; }
    while (j > 0) { lines.push_back("+" + newLines[j-1]); j--; }
    std::reverse(lines.begin(), lines.end());
    for (const auto& l : lines) out += l + "\n";
}

std::string Repository::diffAll() const {
    Snapshot working;
    collectFiles(rootDir, working);
    std::string out;
    std::set<std::string> allPaths;
    for (const auto& p : staging) allPaths.insert(p.first);
    for (const auto& p : working) allPaths.insert(p.first);
    for (const auto& path : allPaths) {
        std::vector<std::string> oldLines, newLines;
        auto it1 = staging.find(path);
        auto it2 = working.find(path);
        if (it1 != staging.end()) oldLines = it1->second;
        if (it2 != working.end()) newLines = it2->second;
        if (oldLines == newLines) continue;
        appendFileDiff(out, path, oldLines, newLines);
    }
    return out;
}

std::string Repository::diffFile(const std::string& fileName, Directory* currentDir) const {
    std::string path = relativePath(currentDir, fileName);
    Snapshot working;
    collectFiles(rootDir, working);
    std::vector<std::string> oldLines, newLines;
    auto it1 = staging.find(path);
    auto it2 = working.find(path);
    if (it1 == staging.end() && it2 == working.end()) {
        throw std::runtime_error("File '" + fileName + "' not found");
    }
    if (it1 != staging.end()) oldLines = it1->second;
    if (it2 != working.end()) newLines = it2->second;
    if (oldLines == newLines) return "";
    std::string out;
    appendFileDiff(out, path, oldLines, newLines);
    return out;
}

bool Repository::isAncestor(int ancestor, int descendant) const {
    if (ancestor == 0 || descendant == 0) return false;
    if (ancestor == descendant) return true;
    std::set<int> visited;
    std::vector<int> stack;
    stack.push_back(descendant);
    while (!stack.empty()) {
        int id = stack.back();
        stack.pop_back();
        if (id == 0 || visited.count(id)) continue;
        if (id == ancestor) return true;
        visited.insert(id);
        for (int p : commits[id-1]->getParents()) stack.push_back(p);
    }
    return false;
}

std::string Repository::merge(const std::string& branchName, const User& user) {
    if (isDetached()) {
        throw std::runtime_error("Cannot merge in detached HEAD state");
    }
    if (mergeInProgress) {
        throw std::runtime_error("Merge already in progress");
    }
    if (branches.count(branchName) == 0) {
        throw std::runtime_error("Branch '" + branchName + "' not found");
    }
    if (branchName == currentBranch) {
        throw std::runtime_error("Cannot merge branch into itself");
    }

    int target = branches[branchName];
    if (headCommit == 0 || target == 0) {
        throw std::runtime_error("Cannot merge: no commits yet");
    }

    if (isAncestor(target, headCommit)) {
        return "Already up to date.";
    }

    if (isAncestor(headCommit, target)) {
        headCommit = target;
        branches[currentBranch] = target;
        applySnapshot(rootDir, lastCommitSnapshot());
        staging = lastCommitSnapshot();
        return "Fast-forward";
    }

    int base = findMergeBase(headCommit, target);
    Snapshot baseSnap;
    if (base != 0) baseSnap = commits[base - 1]->getSnapshot();
    const Snapshot& oursSnap = commits[headCommit - 1]->getSnapshot();
    const Snapshot& theirsSnap = commits[target - 1]->getSnapshot();

    std::set<std::string> allPaths;
    for (const auto& p : baseSnap) allPaths.insert(p.first);
    for (const auto& p : oursSnap) allPaths.insert(p.first);
    for (const auto& p : theirsSnap) allPaths.insert(p.first);

    Snapshot merged;
    bool hasConflict = false;

    for (const auto& path : allPaths) {
        bool bHas = baseSnap.count(path) > 0;
        bool oHas = oursSnap.count(path) > 0;
        bool tHas = theirsSnap.count(path) > 0;
        std::vector<std::string> b, o, t;
        if (bHas) b = baseSnap.at(path);
        if (oHas) o = oursSnap.at(path);
        if (tHas) t = theirsSnap.at(path);

        if (!oHas && !tHas) continue;

        if (!bHas) {
            if (oHas && !tHas) { merged[path] = o; continue; }
            if (!oHas && tHas) { merged[path] = t; continue; }
            if (o == t) { merged[path] = o; continue; }
            bool fc = false;
            merged[path] = mergeFileLines({}, o, t, branchName, fc);
            if (fc) hasConflict = true;
            continue;
        }

        if (!oHas) {
            if (t == b) continue;
            hasConflict = true;
            merged[path] = t;
            continue;
        }
        if (!tHas) {
            if (o == b) continue;
            hasConflict = true;
            merged[path] = o;
            continue;
        }

        if (o == t) { merged[path] = o; continue; }
        if (o == b) { merged[path] = t; continue; }
        if (t == b) { merged[path] = o; continue; }

        bool fc = false;
        merged[path] = mergeFileLines(b, o, t, branchName, fc);
        if (fc) hasConflict = true;
    }

    if (hasConflict) {
        mergeInProgress = true;
        mergeTarget = target;
        conflictedFiles.clear();
        for (const auto& pair : merged) {
            for (const auto& line : pair.second) {
                if (line.find("<<<<<<<") == 0) {
                    conflictedFiles.insert(pair.first);
                    break;
                }
            }
        }
        applySnapshot(rootDir, merged);
        staging = merged;
        return "Automatic merge failed; fix conflicts and then commit the result.";
    }

    int newId = static_cast<int>(commits.size()) + 1;
    std::vector<int> parents = {headCommit, target};
    std::string msg = "Merge branch '" + branchName + "' into " + currentBranch;
    commits.push_back(std::make_unique<Commit>(
        newId, parents, msg, user.getName(), user.getEmail(),
        currentTime(), merged));
    headCommit = newId;
    branches[currentBranch] = newId;
    applySnapshot(rootDir, merged);
    staging = merged;
    return "Merge made by the 'recursive' strategy.";
}


int Repository::findMergeBase(int a, int b) const {
    std::set<int> ancA;
    std::vector<int> stack;
    stack.push_back(a);
    while (!stack.empty()) {
        int x = stack.back(); stack.pop_back();
        if (x == 0 || ancA.count(x)) continue;
        ancA.insert(x);
        for (int p : commits[x-1]->getParents()) stack.push_back(p);
    }

    std::set<int> ancB;
    stack.clear();
    stack.push_back(b);
    while (!stack.empty()) {
        int x = stack.back(); stack.pop_back();
        if (x == 0 || ancB.count(x)) continue;
        ancB.insert(x);
        for (int p : commits[x-1]->getParents()) stack.push_back(p);
    }

    int best = 0;
    for (int x : ancA) {
        if (ancB.count(x) && x > best) best = x;
    }
    return best;
}
bool Repository::isMerging() const {
    return mergeInProgress;
}