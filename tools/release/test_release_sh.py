"""Tests for tools/release/release.sh and tools/git-hooks/commit-msg, on a throwaway repository with its own bare 'origin'.

GitHub is a fake `gh` in PATH: FAKE_CI is the conclusion of the Build run, FAKE_RELEASED=1 says the release exists.
"""

import os
import subprocess
import sys
from pathlib import Path

import pytest

SCRIPT = Path(__file__).with_name("release.sh")
HOOK = Path(__file__).parent.parent / "git-hooks" / "commit-msg"
FAKE_GH = """#!/usr/bin/env bash
case "$1 $2" in
    "run list") echo "${FAKE_CI-success}" ;;
    "release view") [[ ${FAKE_RELEASED-1} == 1 ]] ;;
    *) exit 1 ;;
esac
"""

pytestmark = pytest.mark.skipif(sys.platform == "win32", reason="release.sh is a bash script")


def git(repo, *args):
    return subprocess.run(["git", *args], cwd=repo, check=True, capture_output=True, text=True).stdout.strip()


def write(repo, rel, text):
    path = repo / rel
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(text, encoding="utf-8")


def commit(repo, message, rel, text="x"):
    write(repo, rel, text + message)
    git(repo, "add", "--", rel)
    git(repo, "commit", "-qm", message)


@pytest.fixture
def repo(tmp_path):
    origin, work = tmp_path / "origin.git", tmp_path / "work"
    subprocess.run(["git", "init", "-q", "--bare", "-b", "master", str(origin)], check=True)
    subprocess.run(["git", "init", "-q", "-b", "master", str(work)], check=True)
    git(work, "config", "user.email", "t@example.invalid")
    git(work, "config", "user.name", "t")
    git(work, "config", "commit.gpgsign", "false")
    git(work, "config", "tag.gpgsign", "false")
    git(work, "remote", "add", "origin", str(origin))
    for slug, bundle in (("foo", "Foo"), ("bar-baz", "BarBaz")):
        write(work, f"src/{slug}/CMakeLists.txt", f"project({bundle} VERSION 0.1.0 LANGUAGES CXX)\n")
        write(work, f"src/{slug}/src/version.h", 'constexpr const char* kPluginVersion = "0.1.0";\n')
    git(work, "add", "--", "src")
    git(work, "commit", "-qm", "feat(foo,bar-baz): first version")
    git(work, "push", "-q", "origin", "master")
    git(work, "checkout", "-qb", "pre-release")
    return work


def run(repo, *answers, args=(), **env):
    fake = repo.parent / "bin"
    fake.mkdir(exist_ok=True)
    (fake / "gh").write_text(FAKE_GH)
    (fake / "gh").chmod(0o755)
    text = "".join(a + "\n" for a in answers)
    env = {**os.environ, "PATH": f"{fake}{os.pathsep}{os.environ['PATH']}", **env}
    return subprocess.run(["bash", str(SCRIPT), *args], cwd=repo, input=text, env=env, capture_output=True, text=True,
                          timeout=60)


def merge_to_master(repo):
    git(repo, "push", "-q", "origin", "pre-release:master")


def tag_released(repo, tag):
    git(repo, "tag", tag, "origin/master")
    git(repo, "push", "-q", "origin", tag)


def remote_tags(repo):
    return [line.split("refs/tags/")[1] for line in git(repo, "ls-remote", "--tags", "--refs", "origin").splitlines()]


def head(repo):
    return git(repo, "rev-parse", "HEAD")


def test_first_release_proposes_the_current_version_and_tags_master(repo):
    r = run(repo, "foo", "", "y", "y")
    assert r.returncode == 0, r.stdout + r.stderr
    assert "Current version: 0.1.0" in r.stdout
    assert "Proposed: 0.1.0" in r.stdout
    assert remote_tags(repo) == ["foo-v0.1.0"]
    assert git(repo, "rev-parse", "foo-v0.1.0^{commit}") == git(repo, "rev-parse", "origin/master")


def test_plugin_can_be_chosen_by_number(repo):
    r = run(repo, "1", "", "y", "y")
    assert r.returncode == 0, r.stdout + r.stderr
    assert remote_tags(repo) == ["bar-baz-v0.1.0"]


def test_refusing_the_tag_changes_nothing(repo):
    r = run(repo, "foo", "", "y", "n")
    assert r.returncode != 0
    assert remote_tags(repo) == []
    assert git(repo, "tag") == ""


@pytest.mark.parametrize("message,expected", [
    ("fix(foo): a bug", "0.1.1"),
    ("perf(foo): faster", "0.1.1"),
    ("feat(foo): a knob", "0.2.0"),
    ("feat(foo)!: new state format", "0.2.0"),
    ("docs(foo): words", "0.1.1"),
    ("feat(shared-ui,foo): shared knob", "0.2.0"),
    ("feat(all): new back panel", "0.2.0"),
])
def test_proposal_follows_the_commits_of_the_plugin(repo, message, expected):
    tag_released(repo, "foo-v0.1.0")
    commit(repo, message, "shared/file.txt")
    r = run(repo, "foo", "", "n")
    assert f"Proposed: {expected}" in r.stdout, r.stdout + r.stderr


def test_breaking_change_after_1_0_is_major(repo):
    tag_released(repo, "foo-v1.2.3")
    commit(repo, "fix(foo): state\n\nBREAKING CHANGE: old projects reload defaults", "shared/file.txt")
    r = run(repo, "foo", "", "n")
    assert "Proposed: 2.0.0" in r.stdout, r.stdout + r.stderr


def test_commits_of_other_plugins_do_not_count(repo):
    tag_released(repo, "foo-v0.1.0")
    commit(repo, "feat(bar-baz): theirs", "src/bar-baz/a.txt")
    commit(repo, "fix(foo): mine", "src/foo/a.txt")
    r = run(repo, "foo", "", "n")
    assert "Proposed: 0.1.1" in r.stdout, r.stdout + r.stderr
    assert "theirs" not in r.stdout


def test_commit_touching_the_folder_without_the_scope_is_counted_and_flagged(repo):
    tag_released(repo, "foo-v0.1.0")
    commit(repo, "feat: forgot the scope", "src/foo/a.txt")
    r = run(repo, "foo", "", "n")
    assert "Proposed: 0.2.0" in r.stdout, r.stdout + r.stderr
    assert "scope lacks foo" in r.stdout


@pytest.mark.parametrize("bad", ["0.2", "v0.2.0", "0.02.0", "1.0.0-alpha1", "0.0.9", "0.1.0"])
def test_invalid_or_old_versions_are_asked_again(repo, bad):
    tag_released(repo, "foo-v0.1.0")
    commit(repo, "fix(foo): a bug", "src/foo/a.txt")
    before = head(repo)
    r = run(repo, "foo", bad)
    assert r.returncode != 0
    assert "rejected" in r.stdout + r.stderr
    assert head(repo) == before


def test_skipping_versions_needs_confirmation(repo):
    tag_released(repo, "foo-v0.1.0")
    commit(repo, "fix(foo): a bug", "src/foo/a.txt")
    before = head(repo)
    r = run(repo, "foo", "0.5.0", "n")
    assert r.returncode != 0
    assert "skips" in r.stdout
    assert head(repo) == before


def test_new_version_is_committed_on_the_branch_and_not_tagged_yet(repo):
    tag_released(repo, "foo-v0.1.0")
    commit(repo, "feat(foo): a knob", "src/foo/a.txt")
    write(repo, "unrelated.txt", "not mine")
    r = run(repo, "foo", "", "y")
    assert r.returncode == 0, r.stdout + r.stderr
    assert git(repo, "log", "-1", "--format=%s") == "build(foo): release 0.2.0"
    assert sorted(git(repo, "show", "--name-only", "--format=", "HEAD").split()) == [
        "src/foo/CMakeLists.txt", "src/foo/src/version.h"]
    assert "VERSION 0.2.0" in (repo / "src/foo/CMakeLists.txt").read_text()
    assert '"0.2.0"' in (repo / "src/foo/src/version.h").read_text()
    assert remote_tags(repo) == ["foo-v0.1.0"]
    assert "merge" in r.stdout.lower()

    merge_to_master(repo)
    r = run(repo, "foo", "", "y", "y")
    assert r.returncode == 0, r.stdout + r.stderr
    assert sorted(remote_tags(repo)) == ["foo-v0.1.0", "foo-v0.2.0"]


def test_version_not_yet_on_master_is_not_tagged(repo):
    commit(repo, "build(foo): release 0.2.0", "src/foo/CMakeLists.txt",
           "project(Foo VERSION 0.2.0 LANGUAGES CXX)\n#")
    write(repo, "src/foo/src/version.h", 'constexpr const char* kPluginVersion = "0.2.0";\n')
    git(repo, "commit", "-qam", "build(foo): release 0.2.0 header")
    r = run(repo, "foo", "", "y")
    assert r.returncode != 0
    assert "master" in r.stdout + r.stderr
    assert remote_tags(repo) == []


def test_disagreeing_version_files_stop_the_script(repo):
    write(repo, "src/foo/src/version.h", 'constexpr const char* kPluginVersion = "0.3.0";\n')
    git(repo, "commit", "-qam", "build(foo): header only")
    r = run(repo, "foo")
    assert r.returncode != 0
    assert "version.h" in r.stderr


# --- arguments -------------------------------------------------------------------------------------------------------
def snapshot(repo):
    return head(repo), git(repo, "status", "--porcelain"), git(repo, "tag"), remote_tags(repo)


def test_dry_run_only_suggests(repo):
    tag_released(repo, "foo-v0.1.0")
    commit(repo, "feat(foo): a knob", "src/foo/a.txt")
    before = snapshot(repo)
    r = run(repo, args=("--dry-run", "foo"))
    assert r.returncode == 0, r.stdout + r.stderr
    assert "Proposed: 0.2.0" in r.stdout
    assert snapshot(repo) == before


def test_dry_run_all_reports_every_plugin_without_questions(repo):
    tag_released(repo, "foo-v0.1.0")
    before = snapshot(repo)
    r = run(repo, args=("--all", "--dry-run"))
    assert r.returncode == 0, r.stdout + r.stderr
    assert "== bar-baz" in r.stdout and "== foo" in r.stdout
    assert "nothing to release" in r.stdout
    assert snapshot(repo) == before


def test_all_tags_every_ready_plugin(repo):
    r = run(repo, "", "", "y", "y", args=("--all",))
    assert r.returncode == 0, r.stdout + r.stderr
    assert sorted(remote_tags(repo)) == ["bar-baz-v0.1.0", "foo-v0.1.0"]


def test_all_skips_plugins_with_nothing_new_and_bumps_one_commit_each(repo):
    tag_released(repo, "foo-v0.1.0")
    tag_released(repo, "bar-baz-v0.1.0")
    commit(repo, "fix(all): both", "shared/file.txt")
    start = head(repo)
    r = run(repo, "", "", "y", args=("--all",))
    assert r.returncode == 0, r.stdout + r.stderr
    assert git(repo, "log", "--format=%s", f"{start}..HEAD").splitlines() == [
        "build(foo): release 0.1.1", "build(bar-baz): release 0.1.1"]


def test_all_lets_a_plugin_be_skipped(repo):
    r = run(repo, "-", "", "y", "y", args=("--all",))
    assert r.returncode == 0, r.stdout + r.stderr
    assert remote_tags(repo) == ["foo-v0.1.0"]


@pytest.mark.parametrize("args", [("--nope",), ("nosuch",), ("--all", "foo")])
def test_bad_arguments_are_refused(repo, args):
    r = run(repo, args=args)
    assert r.returncode != 0


def test_more_than_three_tags_are_pushed_one_at_a_time(repo, tmp_path):
    # GitHub creates no tag events when more than three tags arrive in one push.
    hook = tmp_path / "origin.git" / "hooks" / "pre-receive"
    log = tmp_path / "pushes.log"
    hook.write_text(f'#!/usr/bin/env bash\nwc -l >>"{log}"\n')
    hook.chmod(0o755)
    r = run(repo, "", "", "y", "y", args=("--all",))
    assert r.returncode == 0, r.stdout + r.stderr
    assert [line.strip() for line in log.read_text().splitlines()] == ["1", "1"]


# --- safety checks ---------------------------------------------------------------------------------------------------
def test_tag_carries_the_changes_as_its_message(repo):
    tag_released(repo, "foo-v0.1.0")
    commit(repo, "fix(foo): no more clicks", "src/foo/a.txt")
    write(repo, "src/foo/CMakeLists.txt", "project(Foo VERSION 0.1.1 LANGUAGES CXX)\n")
    write(repo, "src/foo/src/version.h", 'constexpr const char* kPluginVersion = "0.1.1";\n')
    git(repo, "commit", "-qam", "build(foo): release 0.1.1")
    merge_to_master(repo)
    r = run(repo, "foo", "", "y", "y")
    assert r.returncode == 0, r.stdout + r.stderr
    assert "no more clicks" in git(repo, "tag", "-l", "--format=%(contents)", "foo-v0.1.1")


@pytest.mark.parametrize("state", ["failure", ""])
def test_master_without_a_green_build_is_not_tagged(repo, state):
    r = run(repo, "foo", "", "y", "y", FAKE_CI=state)
    assert r.returncode != 0
    assert "Build" in r.stdout + r.stderr
    assert remote_tags(repo) == []


def test_uncommitted_changes_stop_the_release(repo):
    write(repo, "src/foo/CMakeLists.txt", "project(Foo VERSION 0.1.0 LANGUAGES CXX)\n# wip\n")
    r = run(repo, "foo", "", "y", "y")
    assert r.returncode != 0
    assert "uncommitted" in r.stderr
    assert remote_tags(repo) == []


def test_commits_missing_from_master_need_an_explicit_yes(repo):
    commit(repo, "fix(foo): not merged yet", "src/foo/a.txt")
    r = run(repo, "foo", "", "n")
    assert r.returncode != 0
    assert "not in origin/master" in r.stdout
    assert remote_tags(repo) == []


def test_a_tag_without_a_release_is_reported(repo):
    tag_released(repo, "foo-v0.1.0")
    r = run(repo, args=("--dry-run", "foo"), FAKE_RELEASED="0")
    assert "no GitHub release" in r.stdout, r.stdout + r.stderr


def test_shared_fix_without_a_plugin_scope_is_listed(repo):
    tag_released(repo, "foo-v0.1.0")
    commit(repo, "fix(shared-ui): a shared bug", "shared/file.txt")
    r = run(repo, args=("--dry-run", "foo"))
    assert "no plug-in in the scope" in r.stdout and "a shared bug" in r.stdout, r.stdout + r.stderr


# --- commit-msg hook -------------------------------------------------------------------------------------------------
def hook(repo, message, *files):
    for rel in files:
        write(repo, rel, "changed " + message)
        git(repo, "add", "--", rel)
    msg = repo.parent / "MSG"
    msg.write_text(message + "\n")
    return subprocess.run(["bash", str(HOOK), str(msg)], cwd=repo, capture_output=True, text=True)


@pytest.mark.parametrize("message,files", [
    ("fix(foo): x", ["src/foo/src/a.cpp"]),
    ("fix(all): x", ["src/foo/src/a.cpp", "src/bar-baz/src/a.cpp"]),
    ("feat(shared-ui,foo): x", ["shared/ui/a.cpp"]),
    ("docs: x", ["src/foo/README.md", "src/foo/docs/a.html"]),
    ("test(shared-ui): x", ["shared/ui/tests/a.cpp"]),
    ("Merge branch 'master' into pre-release", ["src/foo/src/a.cpp"]),
])
def test_hook_accepts(repo, message, files):
    r = hook(repo, message, *files)
    assert r.returncode == 0, r.stderr


@pytest.mark.parametrize("message,files", [
    ("fixed stuff", ["a.txt"]),
    ("fix: x", ["src/foo/src/a.cpp"]),
    ("fix(foo): x", ["src/foo/src/a.cpp", "src/bar-baz/src/a.cpp"]),
    ("fix(shared-ui): x", ["shared/ui/a.cpp"]),
])
def test_hook_rejects(repo, message, files):
    r = hook(repo, message, *files)
    assert r.returncode != 0, message
