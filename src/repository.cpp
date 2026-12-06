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

    auto same = [](bool h1, const std::string& s1, bool h2, const std::string& s2) {
        return h1 == h2 && (!h1 || s1 == s2);
    };

    size_t n = std::max(base.size(), std::max(ours.size(), theirs.size()));
    std::vector<std::string> result;
    for (size_t i = 0; i < n; i++) {
        bool hb = i < base.size();
        bool ho = i < ours.size();
        bool ht = i < theirs.size();
        std::string b = hb ? base[i] : "";
        std::string o = ho ? ours[i] : "";
        std::string t = ht ? theirs[i] : "";

        if (same(ho, o, ht, t)) {
            if (ho) result.push_back(o);
        } else if (same(ho, o, hb, b)) {
            if (ht) result.push_back(t);
        } else if (same(ht, t, hb, b)) {
            if (ho) result.push_back(o);
        } else {
            result.push_back("<<<<<<< HEAD");
            result.push_back(o);
            result.push_back("=======");
            result.push_back(t);
            result.push_back(">>>>>>> " + branchName);
            hasConflict = true;
        }
    }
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
bool Repository::hasUncommittedChanges() const {
    if (staging != lastCommitSnapshot()) {
        return true;
    }
    Snapshot working;
    collectFiles(rootDir, working);
    for (const auto& pair : staging) {
        auto it = working.find(pair.first);
        if (it == working.end() || it->second != pair.second) {
            return true;
        }
    }
    return false;
}

void Repository::checkUntrackedCollision(const Snapshot& target) const {
    Snapshot working;
    collectFiles(rootDir, working);
    for (const auto& pair : target) {
        if (working.count(pair.first) > 0 && staging.count(pair.first) == 0) {
            throw std::runtime_error("Untracked file '" + pair.first +
                                     "' would be overwritten. Move or remove it first");
        }
    }
}

void Repository::applySnapshot(Directory* dir, const Snapshot& snap) {
    (void)dir;

    for (const auto& pair : staging) {
        if (snap.count(pair.first) > 0) continue;
        const std::string& rel = pair.first;
        Directory* cur = rootDir;
        size_t pos = 0;
        bool ok = true;
        while (true) {
            size_t next = rel.find('/', pos);
            if (next == std::string::npos) break;
            std::string part = rel.substr(pos, next - pos);
            cur = cur->getSubdir(part);
            if (cur == nullptr) { ok = false; break; }
            pos = next + 1;
        }
        if (ok) {
            std::string fileName = rel.substr(pos);
            if (cur->hasFile(fileName)) {
                cur->removeFile(fileName);
            }
        }
    }

    for (const auto& pair : snap) {
        std::string rel = pair.first;
        Directory* cur = rootDir;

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
    if (mergeInProgress) {
        throw std::runtime_error("You have not concluded your merge. Commit your changes first");
    }
    if (hasUncommittedChanges()) {
        throw std::runtime_error("You have uncommitted changes. Commit or discard them first");
    }
    static const Snapshot empty;
    int id = branches[name];
    Snapshot target = (id == 0) ? empty : commits[id - 1]->getSnapshot();
    checkUntrackedCollision(target);
    applySnapshot(rootDir, target);
    currentBranch = name;
    headCommit = id;
    staging = target;
}

void Repository::checkoutCommit(int id) {
    if (id < 1 || id > static_cast<int>(commits.size())) {
        throw std::runtime_error("Commit " + std::to_string(id) + " not found");
    }
    if (mergeInProgress) {
        throw std::runtime_error("You have not concluded your merge. Commit your changes first");
    }
    if (hasUncommittedChanges()) {
        throw std::runtime_error("You have uncommitted changes. Commit or discard them first");
    }
    Snapshot target = commits[id - 1]->getSnapshot();
    checkUntrackedCollision(target);
    applySnapshot(rootDir, target);
    currentBranch = "";
    headCommit = id;
    staging = target;
}
void Repository::appendFileDiff(std::string& out, const std::string& path,
                                 const std::vector<std::string>& oldLines,
                                 const std::vector<std::string>& newLines) const {
    (void)path;
    size_t n = std::max(oldLines.size(), newLines.size());
    for (size_t i = 0; i < n; i++) {
        bool hasOld = i < oldLines.size();
        bool hasNew = i < newLines.size();
        if (hasOld && hasNew && oldLines[i] == newLines[i]) continue;
        out += "Line " + std::to_string(i + 1) + ":\n";
        if (hasOld) out += "- " + oldLines[i] + "\n";
        if (hasNew) out += "+ " + newLines[i] + "\n";
    }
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
        out += "File: " + path + "\n";
        appendFileDiff(out, path, oldLines, newLines);
    }
    return out;
}

std::string Repository::diffFile(const std::string& fileName, Directory* currentDir) const {
    std::string path = relativePath(currentDir, fileName);
    File* f = currentDir->getFile(fileName);
    auto it = staging.find(path);
    if (f == nullptr) {
        throw std::runtime_error("File '" + fileName + "' not found");
    }
    if (it == staging.end()) {
        throw std::runtime_error("File '" + fileName + "' is untracked (not in staging)");
    }
    const std::vector<std::string>& oldLines = it->second;
    const std::vector<std::string> newLines = f->getLines();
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
    if (hasUncommittedChanges()) {
        throw std::runtime_error("You have uncommitted changes. Commit or discard them first");
    }

    int target = branches[branchName];
    if (headCommit == 0 || target == 0) {
        throw std::runtime_error("Cannot merge: no commits yet");
    }

    if (isAncestor(target, headCommit)) {
        return "Already up to date.";
    }

    if (isAncestor(headCommit, target)) {
        Snapshot targetSnap = commits[target - 1]->getSnapshot();
        checkUntrackedCollision(targetSnap);
        applySnapshot(rootDir, targetSnap);
        headCommit = target;
        branches[currentBranch] = target;
        staging = targetSnap;
        return "Fast-forward";
    }

    int base = findMergeBase(headCommit, target);
    Snapshot baseSnap;
    if (base != 0) baseSnap = commits[base - 1]->getSnapshot();
    const Snapshot oursSnap = commits[headCommit - 1]->getSnapshot();
    const Snapshot theirsSnap = commits[target - 1]->getSnapshot();

    std::set<std::string> allPaths;
    for (const auto& p : baseSnap) allPaths.insert(p.first);
    for (const auto& p : oursSnap) allPaths.insert(p.first);
    for (const auto& p : theirsSnap) allPaths.insert(p.first);

    Snapshot merged;
    std::set<std::string> conflicts;
    std::string messages;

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
            if (fc) {
                conflicts.insert(path);
                messages += "CONFLICT (content): Merge conflict in " + path + "\n";
            }
            continue;
        }

        if (!oHas) {
            if (t == b) continue;
            conflicts.insert(path);
            messages += "CONFLICT (delete/modify): " + path + "\n";
            merged[path] = t;
            continue;
        }
        if (!tHas) {
            if (o == b) continue;
            conflicts.insert(path);
            messages += "CONFLICT (delete/modify): " + path + "\n";
            merged[path] = o;
            continue;
        }

        if (o == t) { merged[path] = o; continue; }
        if (o == b) { merged[path] = t; continue; }
        if (t == b) { merged[path] = o; continue; }

        bool fc = false;
        merged[path] = mergeFileLines(b, o, t, branchName, fc);
        if (fc) {
            conflicts.insert(path);
            messages += "CONFLICT (content): Merge conflict in " + path + "\n";
        }
    }

    checkUntrackedCollision(merged);

    if (!conflicts.empty()) {

        applySnapshot(rootDir, merged);

        staging = merged;
        for (const auto& path : conflicts) {
            auto it = oursSnap.find(path);
            if (it != oursSnap.end()) {
                staging[path] = it->second;
            } else {
                staging.erase(path);
            }
        }
        mergeInProgress = true;
        mergeTarget = target;
        conflictedFiles = conflicts;
        return messages + "Automatic merge failed; fix conflicts and then commit the result.";
    }

    int newId = static_cast<int>(commits.size()) + 1;
    std::vector<int> parents = {headCommit, target};
    std::string msg = "Merge branch '" + branchName + "' into " + currentBranch;
    commits.push_back(std::make_unique<Commit>(
        newId, parents, msg, user.getName(), user.getEmail(),
        currentTime(), merged));
    applySnapshot(rootDir, merged);
    headCommit = newId;
    branches[currentBranch] = newId;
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
