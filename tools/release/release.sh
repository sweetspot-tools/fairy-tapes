#!/usr/bin/env bash
# Interactive release of the Fairy Tapes plug-ins.
#
#   tools/release/release.sh [--dry-run] [--all | <plugin>]
#
#   <plugin>    folder under src/; asked when neither it nor --all is given
#   --all       every plug-in; those with nothing new are skipped, "-" skips one by hand
#   --dry-run   only print current, last released and proposed version: no questions, no changes
#
# A new version is written to CMakeLists.txt and version.h and committed on pre-release; once it is merged into master
# (green Build), run the script again to tag origin/master and push the tags, which starts
# .github/workflows/release.yml. Nothing is committed, tagged or pushed without a "y".

set -euo pipefail

die() { echo "release: $*" >&2; exit 1; }
usage() { sed -n '3,8s/^# \{0,1\}//p' "$0"; }

# ask <prompt> <variable>: end of input aborts.
ask() {
    local reply
    printf '%s ' "$1"
    IFS= read -r reply || { echo; die "aborted"; }
    printf -v "$2" '%s' "$reply"
}

confirm() {
    local answer
    ask "$1 [y/N]" answer
    [[ $answer == [yY] ]] || die "aborted, nothing changed"
}

readonly SEMVER='^(0|[1-9][0-9]*)\.(0|[1-9][0-9]*)\.(0|[1-9][0-9]*)$'
readonly SUBJECT='^([a-z]+)(\(([^)]*)\))?(!)?:'

# version_gt a b: a is strictly newer than b.
version_gt() { [[ $1 != "$2" && $(printf '%s\n%s\n' "$1" "$2" | sort -V | tail -n1) == "$1" ]]; }

# bump <version> <level: 1 patch, 2 minor, 3 major>. Below 1.0.0 a breaking change raises the minor number.
bump() {
    local major minor patch level=$2
    IFS=. read -r major minor patch <<<"$1"
    if (( level == 3 && major == 0 )); then level=2; fi
    case $level in
        3) echo "$((major + 1)).0.0" ;;
        2) echo "$major.$((minor + 1)).0" ;;
        *) echo "$major.$minor.$((patch + 1))" ;;
    esac
}

cmake_version() { sed -nE 's/^[[:space:]]*project\([[:space:]]*[A-Za-z0-9_]+[[:space:]]+VERSION[[:space:]]+([0-9]+\.[0-9]+\.[0-9]+).*/\1/p' | head -n1; }

last_release() {
    git tag -l "$1-v*" | sed -nE "s/^$1-v([0-9]+\.[0-9]+\.[0-9]+)$/\1/p" | sort -V | tail -n1
}

# commit_info <hash>: sets C_SUBJECT, C_TYPE, C_SCOPE (",a,b,"), C_LEVEL.
commit_info() {
    C_SUBJECT=$(git log -1 --format=%s "$1")
    C_TYPE= C_SCOPE=,, C_LEVEL=0
    local bang=
    if [[ $C_SUBJECT =~ $SUBJECT ]]; then
        C_TYPE=${BASH_REMATCH[1]} C_SCOPE=",${BASH_REMATCH[3]// /}," bang=${BASH_REMATCH[4]}
    fi
    case $C_TYPE in
        feat) C_LEVEL=2 ;;
        fix | perf) C_LEVEL=1 ;;
    esac
    if [[ -n $bang ]] || git log -1 --format=%b "$1" | grep -qE '^BREAKING[ -]CHANGE:'; then C_LEVEL=3; fi
}

names_a_plugin() {
    local p
    [[ $C_SCOPE == *,all,* ]] && return 0
    for p in "${plugins[@]}"; do
        [[ $C_SCOPE == *",$p,"* ]] && return 0
    done
    return 1
}

# assess <plugin>: prints its state, sets CURRENT, LAST, PROPOSED and NOTHING.
assess() {
    local plugin=$1 cmake_file=src/$1/CMakeLists.txt header=src/$1/src/version.h
    CURRENT=$(cmake_version <"$cmake_file")
    [[ -n $CURRENT ]] || die "$cmake_file: no project(<Bundle> VERSION x.y.z)"
    grep -qF "\"$CURRENT\"" "$header" || die "$header does not hold \"$CURRENT\" like $cmake_file: fix the two files first"
    LAST=$(last_release "$plugin")
    NOTHING=0
    echo
    echo "== $plugin"
    echo "Current version: $CURRENT"
    echo "Last release:    ${LAST:-none}"
    if [[ -z $LAST ]]; then
        PROPOSED=$CURRENT
        echo "Proposed: $PROPOSED"
        return
    fi
    if command -v gh >/dev/null && ! gh release view "$plugin-v$LAST" >/dev/null 2>&1; then
        echo "WARNING: tag $plugin-v$LAST has no GitHub release: check 'gh run list --workflow Release' and re-run it."
    fi

    local hash note level=0 listed=0 orphans=()
    echo "Commits since $plugin-v$LAST:"
    while read -r hash; do
        commit_info "$hash"
        note=
        if [[ $C_SCOPE != *",$plugin,"* && $C_SCOPE != *,all,* ]]; then
            if [[ -z $(git diff-tree --no-commit-id --name-only -r "$hash" -- "src/$plugin") ]]; then
                if (( C_LEVEL )) && ! names_a_plugin &&
                    [[ -n $(git diff-tree --no-commit-id --name-only -r "$hash" -- shared) ]]; then
                    orphans+=("$(git log -1 --format='%h %s' "$hash")")
                fi
                continue
            fi
            note="  [scope lacks $plugin]"
        fi
        # The version commit written by this script is not a change.
        [[ $C_SUBJECT == "build($plugin): release "* ]] && continue
        listed=1
        echo "  $(git log -1 --format=%h "$hash") $C_SUBJECT$note"
        if (( C_LEVEL > level )); then level=$C_LEVEL; fi
    done < <(git rev-list --no-merges --reverse "$plugin-v$LAST..HEAD")
    (( listed )) || echo "  (none)"
    if (( ${#orphans[@]} )); then
        echo "Check these, shared/ changes with no plug-in in the scope (not counted):"
        printf '  %s\n' "${orphans[@]}"
    fi

    PROPOSED=$(bump "$LAST" "$level")
    # A version already raised in the files wins over a smaller proposal.
    if version_gt "$CURRENT" "$PROPOSED"; then PROPOSED=$CURRENT; fi
    if (( level == 0 )) && [[ $CURRENT == "$LAST" ]]; then
        NOTHING=1
        echo "No feat, fix or perf commit: nothing to release."
    fi
    echo "Proposed: $PROPOSED"
}

# choose_version: asks and validates, sets VERSION ("" = skipped, only with --all).
choose_version() {
    local hint=$PROPOSED
    (( all )) && hint="$PROPOSED, - to skip"
    while true; do
        ask "Version to release [$hint]:" VERSION
        if (( all )) && [[ $VERSION == - ]]; then VERSION=; return; fi
        VERSION=${VERSION:-$PROPOSED}
        if [[ ! $VERSION =~ $SEMVER ]]; then
            echo "rejected: '$VERSION' is not MAJOR.MINOR.PATCH (no 'v', no suffix, no leading zeros)"
        elif [[ -n $LAST ]] && ! version_gt "$VERSION" "$LAST"; then
            echo "rejected: $VERSION is not newer than the released $LAST"
        elif version_gt "$CURRENT" "$VERSION"; then
            echo "rejected: $VERSION is older than $CURRENT, already in the files"
        else
            break
        fi
    done
    [[ $VERSION == "$CURRENT" ]] && return
    local base=${LAST:-$CURRENT}
    if [[ $VERSION != "$(bump "$base" 1)" && $VERSION != "$(bump "$base" 2)" && $VERSION != 1.0.0 ]] &&
        ! { (( ${base%%.*} > 0 )) && [[ $VERSION == "$(bump "$base" 3)" ]]; }; then
        confirm "$VERSION skips versions after $base. Use it anyway?"
    fi
}

# Message of the annotated tag, which release.yml publishes as release notes.
tag_message() {
    local plugin=$1 version=$2 last hash
    last=$(last_release "$plugin")
    printf '%s %s\n\n' "$plugin" "$version"
    if [[ -z $last ]]; then
        echo "First release."
        return
    fi
    echo "Changes since $last:"
    while read -r hash; do
        commit_info "$hash"
        (( C_LEVEL )) || continue
        if [[ $C_SCOPE == *",$plugin,"* || $C_SCOPE == *,all,* ]] ||
            [[ -n $(git diff-tree --no-commit-id --name-only -r "$hash" -- "src/$plugin") ]]; then
            echo "- $C_SUBJECT"
        fi
    done < <(git rev-list --no-merges --reverse "$plugin-v$last..origin/master")
}

# --- arguments --------------------------------------------------------------------------------------------------------
all=0 dry=0 wanted=
for arg in "$@"; do
    case $arg in
        --all) all=1 ;;
        --dry-run) dry=1 ;;
        -h | --help) usage; exit 0 ;;
        -*) die "unknown option '$arg'" ;;
        *) [[ -z $wanted ]] || die "one plug-in at a time, or --all"; wanted=$arg ;;
    esac
done
[[ $all == 0 || -z $wanted ]] || die "give either --all or a plug-in"

root=$(git rev-parse --show-toplevel) || die "not inside a git repository"
cd "$root"
git fetch --quiet --tags origin || die "cannot fetch from origin"

plugins=()
for dir in src/*/; do
    [[ -f $dir/CMakeLists.txt ]] && plugins+=("$(basename "$dir")")
done
(( ${#plugins[@]} )) || die "no plug-in under src/"

if [[ -d tools/git-hooks && $(git config core.hooksPath || true) != tools/git-hooks ]]; then
    echo "Note: the commit scope hook is off. Enable it with: git config core.hooksPath tools/git-hooks"
fi
if (( ! dry )) && [[ -n $(git status --porcelain --untracked-files=no --ignore-submodules=dirty) ]]; then
    die "uncommitted changes in the working tree: commit them (or use --dry-run)"
fi

# --- which plug-ins ---------------------------------------------------------------------------------------------------
if (( all )); then
    selected=("${plugins[@]}")
else
    if [[ -z $wanted ]]; then
        for i in "${!plugins[@]}"; do printf '  %d) %s\n' "$((i + 1))" "${plugins[$i]}"; done
        ask "Which plug-in (number or name)?" wanted
    fi
    selected=()
    for i in "${!plugins[@]}"; do
        if [[ $wanted == "$((i + 1))" || $wanted == "${plugins[$i]}" ]]; then selected=("${plugins[$i]}"); fi
    done
    (( ${#selected[@]} )) || die "no plug-in '$wanted'"
fi

# --- versions ---------------------------------------------------------------------------------------------------------
bumps=() tags=()
for plugin in "${selected[@]}"; do
    assess "$plugin"
    (( dry )) && continue
    (( all && NOTHING )) && continue
    choose_version
    [[ -n $VERSION ]] || continue
    if [[ $VERSION != "$CURRENT" ]]; then
        bumps+=("$plugin $CURRENT $VERSION")
    else
        tags+=("$plugin $VERSION")
    fi
done
(( dry )) && exit 0
echo

# --- new versions: commit them ----------------------------------------------------------------------------------------
if (( ${#bumps[@]} )); then
    branch=$(git branch --show-current)
    [[ $branch == pre-release ]] || die "versions are raised on pre-release, this is '${branch:-detached HEAD}'"
    if git rev-parse -q --verify origin/pre-release >/dev/null; then
        [[ $(git rev-list --count HEAD..origin/pre-release) == 0 ]] || die "pre-release is behind origin: pull first"
    fi
    printf 'New version: %s\n' "${bumps[@]}"
    confirm "Write them to CMakeLists.txt and version.h and commit?"
    for entry in "${bumps[@]}"; do
        read -r plugin old new <<<"$entry"
        cmake_file=src/$plugin/CMakeLists.txt header=src/$plugin/src/version.h
        sed -i.bak -E "s/^([[:space:]]*project\([^)]*VERSION[[:space:]]+)${old//./\\.}/\1$new/" "$cmake_file"
        sed -i.bak "s/\"${old//./\\.}\"/\"$new\"/" "$header"
        rm -f "$cmake_file.bak" "$header.bak"
        git commit --quiet -m "build($plugin): release $new" -- "$cmake_file" "$header"
    done
    echo "Committed. Next: push pre-release, merge it into master with a green Build, run this script again to tag."
    if (( ${#tags[@]} )); then echo "Not tagged yet, they are offered again then: ${tags[*]%% *}"; fi
    exit 0
fi

# --- tag master -------------------------------------------------------------------------------------------------------
(( ${#tags[@]} )) || { echo "Nothing to release."; exit 0; }

ready=()
for entry in "${tags[@]}"; do
    read -r plugin version <<<"$entry"
    tag=$plugin-v$version
    on_master=$(git show "origin/master:src/$plugin/CMakeLists.txt" 2>/dev/null | cmake_version)
    problem=
    if git rev-parse -q --verify "refs/tags/$tag" >/dev/null; then
        problem="tag $tag already exists"
    elif [[ $on_master != "$version" ]]; then
        problem="origin/master has version '${on_master:-none}' of $plugin, not $version: push and merge into master first"
    fi
    if [[ -n $problem ]]; then
        (( all )) || die "$problem"
        echo "Skipping $plugin: $problem"
        continue
    fi
    ready+=("$entry")
done
(( ${#ready[@]} )) || die "nothing is ready to tag"

sha=$(git rev-parse origin/master)
if command -v gh >/dev/null; then
    state=$(gh run list --workflow Build --branch master --commit "$sha" --limit 1 --json conclusion \
        --jq '.[0].conclusion') || die "cannot read the Build run from GitHub (gh auth status)"
    [[ $state == success ]] || die "the Build run on origin/master is '${state:-missing or still running}', not success"
else
    confirm "gh is not installed: did the Build run on origin/master succeed?"
fi

paths=(shared)
for entry in "${ready[@]}"; do paths+=("src/${entry%% *}"); done
# --cherry-pick drops commits that reached master under another hash.
left_out=$(git log --no-merges --cherry-pick --right-only --format='  %h %s' origin/master...HEAD -- "${paths[@]}")
if [[ -n $left_out ]]; then
    echo "These commits are not in origin/master, so not in the release:"
    echo "$left_out"
    confirm "Release without them?"
fi

confirm "Tried in a host (open and close the editor, save and reload a project, automation, meters)?"
echo "To tag $(git log -1 --format='%h %s' origin/master):"
for entry in "${ready[@]}"; do echo "  ${entry/ /-v}"; done
confirm "Create and push these tags (this publishes the releases)?"

# One push per tag: GitHub creates no events when more than three tags arrive together.
for entry in "${ready[@]}"; do
    read -r plugin version <<<"$entry"
    tag=$plugin-v$version
    tag_message "$plugin" "$version" | git tag -a -F - "$tag" origin/master
    git push --quiet origin "refs/tags/$tag" || { git tag -d "$tag" >/dev/null; die "push of $tag failed, local tag removed"; }
    echo "Pushed $tag"
done
echo "Follow the builds with 'gh run list --workflow Release', then merge master back into pre-release."
