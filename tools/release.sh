#!/usr/bin/env bash
# Cut a release from a commit on dev: fast-forward main to it, tag it (which starts release.yml), and wait for the
# DRAFT release. Its notes are release/release-notes.md at that commit (write them before; they say what this release
# adds or fixes, and link the README for the rest). Then check every package on its own platform
# (docs/handoffs/HANDOFF-release.md, Release checks) and publish by hand: gh release edit vVERSION --draft=false
#
# release.yml takes the packages of the commit's green RELEASE-MODE validate run (the files that were tested) and only
# signs the Android one. That run is started by hand on dev, and its packages stay for 30 days:
#   gh workflow run validate.yml --ref dev -f release=true -f vname=0.91.0
#
#   tools/release.sh VERSION SHA              e.g. tools/release.sh 0.91.0 1a2b3c4
#   tools/release.sh VERSION SHA --build      the old way: any green validate run will do, and release.yml builds
#                                             every package again (needs GitHub's Macs)
#   tools/release.sh check VERSION SHA [RUN]  only look: is there a run whose packages can be released?
#   tools/release.sh fetch VERSION SHA RUN DIR   (release.yml) download that run's packages into DIR and compare them;
#                                             RUN may be '' (find it). Nothing is left in DIR when anything differs
# check and a release stop when the notes are still the last release's. SAME_NOTES=1 lets them pass (the same text once
# more, or the new one goes onto the draft by hand: gh release edit vVERSION --notes-file FILE)
# Stopped after the tag? Start the same command again: it goes on where it was.
set -euo pipefail
cd "$(dirname "$0")/.."

die() {
  if [ "${GITHUB_ACTIONS:-}" = true ]; then echo "::error::$*"; else echo "$*"; fi >&2
  exit 1
}

# GitHub answers 502 now and then
api() {
  local try
  for try in 1 2 3; do
    gh api "$@" && return 0
    sleep "${API_WAIT:-5}"
  done
  return 1
}

HOW="start one: gh workflow run validate.yml --ref dev -f release=true -f vname=VERSION (dev must stand on the commit)"

# The five artifacts of a release-mode run: the list, and the packages
ARTIFACTS="packages windows linux macos android-unsigned"

# The run's artifacts, oldest first: name, id, expired, digest, expires. A run that was started again can hold two of a
# name: the last one counts
artifacts() {
  api --paginate "repos/$REPO/actions/runs/$1/artifacts?per_page=100" \
    --jq '.artifacts[] | [.created_at, .name, .id, .expired, .digest // "none", .expires_at] | @tsv' | sort | cut -f2-
}

# Sets RUN and LIST (its artifacts) when RUN's packages can be released as VERSION at SHA; stops otherwise
check_run() {
  local info path sha status conclusion event head name line
  [[ $RUN =~ ^[0-9]+$ ]] || die "'$RUN' is not a run's number."
  info=$(api "repos/$REPO/actions/runs/$RUN" --jq \
    '[.path, .head_sha, .status, .conclusion // "none", .event, .head_repository.full_name // "none"] | @tsv') ||
    die "Can't read run $RUN."
  IFS=$'\t' read -r path sha status conclusion event head <<< "$info"
  [ "${path%%@*}" = .github/workflows/validate.yml ] || die "Run $RUN is $path, not validate.yml."
  [ "$head" = "$REPO" ] || die "Run $RUN is of $head, not of $REPO."
  [ "$event" = workflow_dispatch ] || die "Run $RUN was started by '$event'; release-mode runs are started by hand."
  [ "$sha" = "$SHA" ] || die "Run $RUN built commit $sha, not $SHA."
  [ "$status" = completed ] || die "Run $RUN isn't finished ($status)."
  [ "$conclusion" = success ] || die "Run $RUN isn't green ($conclusion)."
  LIST=$(artifacts "$RUN") || die "Can't read the artifacts of run $RUN."
  grep -q "^packages-$SHA"$'\t' <<< "$LIST" ||
    die "Run $RUN is not a release-mode build (it has no packages-$SHA); $HOW"
  for name in $ARTIFACTS; do
    line=$(artifact "$name")
    [ -n "$line" ] || die "Run $RUN has no $name-$SHA."
    IFS=$'\t' read -r _ _ expired digest expires <<< "$line"
    [ "$expired" = false ] || die "$name-$SHA of run $RUN has expired ($expires); $HOW, or release with --build"
    [[ $digest =~ ^sha256:[0-9a-f]{64}$ ]] || die "GitHub gives no SHA-256 for $name-$SHA of run $RUN ($digest)."
  done
}

artifact() { grep "^$1-$SHA"$'\t' <<< "$LIST" | tail -1 || true; }

# The newest green release-mode run of SHA. With none: says what there is instead
find_run() {
  local runs run
  runs=$(api "repos/$REPO/actions/workflows/validate.yml/runs?head_sha=$SHA&status=success&per_page=50" \
    --jq '.workflow_runs[] | select(.event == "workflow_dispatch") | .id') || die "Can't read the validate runs."
  for run in $runs; do
    if artifacts "$run" | grep "^packages-$SHA"$'\t' > /dev/null; then RUN=$run; return; fi
  done
  [ -z "$runs" ] || die "No green RELEASE-MODE validate run for $SHA (green, but not release mode: ${runs//$'\n'/ }); $HOW"
  die "No green release-mode validate run for $SHA; $HOW"
}

# One artifact's files into a folder, only if they are what GitHub took in
take() {
  local name=$1 to=$2 id digest got
  IFS=$'\t' read -r _ id _ digest _ <<< "$(artifact "$name")"
  mkdir -p "$to"
  api "repos/$REPO/actions/artifacts/$id/zip" > "$to.zip" || die "Can't download $name-$SHA (artifact $id)."
  got=$(sha256sum "$to.zip" | cut -c1-64)
  [ "sha256:$got" = "$digest" ] || die "$name-$SHA (artifact $id) has SHA-256 $got, GitHub says $digest."
  unzip -q "$to.zip" -d "$to"
  rm "$to.zip"
}

# packages.txt (validate.yml, package-list): what the run says it built. Into WORK/packages
read_list() {
  local list=$1/packages/packages.txt n P=SkiesOfArcadiaLegends-v$VERSION
  take packages "$1/packages"
  [ -s "$list" ] || die "Run $RUN's packages-$SHA holds no packages.txt."
  grep -qx "commit $SHA" "$list" || die "Run $RUN's list is for another commit: $(grep '^commit ' "$list")"
  grep -qx "version $VERSION" "$list" || die "Run $RUN built $(grep '^version ' "$list"), not $VERSION."
  grep -qx "run $RUN" "$list" || die "Run $RUN's list is of another run: $(grep '^run ' "$list")"
  sed -n 's/^sha256 //p' "$list" > "$1/sums"
  printf '%s\n' "$P-android-unsigned.apk" "$P-linux.tar.gz" "$P-macos.zip" "$P-windows.zip" "$P-x86_64.AppImage" \
    | LC_ALL=C sort > "$1/names"
  n=$(cut -c67- "$1/sums" | LC_ALL=C sort)
  [ "$n" = "$(cat "$1/names")" ] || die "Run $RUN's list doesn't name the five packages of $VERSION: ${n//$'\n'/ }"
}

# The notes at SHA: there, and not the text of the last release before it. check says this first, so it can be asked
# before the build
check_notes() {
  local notes=release/release-notes.md last
  [ -n "$(git show "$SHA:$notes" 2>/dev/null)" ] || die "$notes is missing or empty at $SHA"
  last=$(git describe --tags --abbrev=0 --match 'v[0-9]*' "$SHA^" 2>/dev/null) ||
    die "No earlier v tag here to compare $notes with; first: git fetch --tags"
  if [ "$(git rev-parse "$SHA:$notes")" != "$(git rev-parse -q --verify "$last:$notes")" ]; then
    echo "The notes are not those of $last."
  elif [ -n "${SAME_NOTES:-}" ]; then
    echo "The notes are those of $last, as asked."
  else
    die "$notes at $SHA is still the text of $last. Write the new one before the build. Built already? SAME_NOTES=1, and the new text goes onto the draft."
  fi
}

usage() { sed -n '/^#   tools/,/^# Stopped/p' tools/release.sh | sed 's/^# \{0,1\}//'; exit 1; }
MODE=release
case "${1:-}" in check | fetch) MODE=$1; shift ;; esac
VERSION=${1:-} BUILD=
[ -n "$VERSION" ] && [ -n "${2:-}" ] || usage
SHA=$(git rev-parse --verify "$2^{commit}")
TAG=v$VERSION
[[ $TAG =~ ^v[0-9]+\.[0-9]+\.[0-9]+(-[0-9A-Za-z.]+)?$ ]] || die "$TAG is not vMAJOR.MINOR.PATCH[-suffix]"
REPO=${GITHUB_REPOSITORY:-$(gh repo view --json nameWithOwner --jq .nameWithOwner)}
RUN=
WORK=$(mktemp -d)
trap 'rm -rf "$WORK"' EXIT

if [ "$MODE" != release ]; then
  [ "$MODE" = fetch ] || check_notes
  RUN=${3:-}
  [ -n "$RUN" ] || find_run
  check_run
  read_list "$WORK"
  echo "Run $RUN has the packages of $TAG at $SHA:"
  sed 's/^/  /' "$WORK/sums"
  [ "$MODE" = fetch ] || { echo "kept until $(artifact windows | cut -f5)"; exit 0; }

  DIR=${4:?usage: tools/release.sh fetch VERSION SHA RUN DIR}
  [ ! -e "$DIR" ] || die "$DIR is there already."
  # On DIR's own disk; it gets its name only when everything fits
  mkdir -p "$(dirname "$DIR")"
  NEW=$(mktemp -d "$DIR.XXXXXX")
  trap 'rm -rf "$WORK" "$NEW"' EXIT
  for name in windows linux macos android-unsigned; do take "$name" "$NEW/$name"; done
  # Exactly the five packages (each may have its .sha256 beside it), each with the list's SHA-256
  (cd "$NEW" && find . -type f ! -name '*.sha256' -printf '%f\n' | LC_ALL=C sort) > "$WORK/there"
  diff "$WORK/names" "$WORK/there" || die "Run $RUN's artifacts don't hold exactly the five packages."
  while read -r sum name; do
    got=$(sha256sum "$NEW"/*/"$name" | cut -c1-64)
    [ "$got" = "$sum" ] || die "$name has SHA-256 $got, run $RUN's list says $sum."
  done < "$WORK/sums"
  cp "$WORK/packages/packages.txt" "$NEW/packages.txt"
  chmod 755 "$NEW"
  mv "$NEW" "$DIR"
  echo "All five are the files run $RUN built."
  exit 0
fi

case "${3:-}" in '') ;; --build) BUILD=1 ;; *) usage ;; esac
check_notes

git fetch -q origin dev main
git merge-base --is-ancestor "$SHA" origin/dev || die "$SHA is not on origin/dev -- stopping."
git merge-base --is-ancestor origin/main "$SHA" || die "main is not behind $SHA -- stopping."
gh release view "$TAG" --repo "$REPO" >/dev/null 2>&1 && die "The release $TAG is there already -- stopping."
TAGGED=$(git ls-remote origin "refs/tags/$TAG" | cut -f1)
[ -z "$TAGGED" ] || [ "$TAGGED" = "$SHA" ] || die "$TAG already exists on $TAGGED -- stopping."

if [ -n "$BUILD" ]; then
  # Which run the tag's push takes isn't ours to say: with release-mode packages there, it would release those
  if (find_run) > /dev/null 2>&1; then die "$SHA has a green release-mode run: release that one (without --build)."; fi
  N=$(gh run list --repo "$REPO" --workflow validate.yml --commit "$SHA" --json conclusion --jq '[.[] | select(.conclusion == "success")] | length')
  [ "$N" -gt 0 ] || die "no green validate run for $SHA -- stopping."
else
  find_run
  check_run
  read_list "$WORK"
  echo "Releasing the packages of run $RUN (kept until $(artifact windows | cut -f5)):"
  sed 's/^/  /' "$WORK/sums"
fi

if [ -n "$TAGGED" ]; then
  echo "1/3, 2/3 $TAG is on $SHA already; going on"
else
  echo "1/3 fast-forwarding main to $SHA"
  git push origin "$SHA:refs/heads/main"
  echo "2/3 tagging $TAG (starts release.yml)"
  git tag "$TAG" "$SHA" 2>/dev/null || [ "$(git rev-parse "$TAG^{commit}")" = "$SHA" ] || die "the local tag $TAG is on another commit"
  git push origin "$TAG"
fi

# The tag's push starts release.yml with the tested packages. --build: that one stops by itself (no release-mode run),
# and the one started by hand builds. On the private repo, pushes have been recorded without starting workflows
# (2026-10-13): if no run shows up for the tag, start it by hand on the tag
EVENT=push
[ -z "$BUILD" ] || EVENT=workflow_dispatch
latest() {
  gh run list --repo "$REPO" --workflow release.yml --branch "$TAG" --limit 20 --json databaseId,event,status,conclusion \
    --jq "[.[] | select(\"$1\" == \"any\" or .event == \"$1\")][0] // empty | \"\(.databaseId) \(.status) \(.conclusion)\""
}
if [ -z "$BUILD" ]; then
  for _ in 1 2 3 4 5 6; do [ -n "$(latest any)" ] && break; sleep "${RUN_WAIT:-20}"; done
fi
if [ -n "$BUILD" ] && [ -z "$(latest $EVENT)" ]; then
  echo "   starting release.yml on $TAG, building everything again"
  gh workflow run release.yml --repo "$REPO" --ref "$TAG" -f packages=build
elif [ -z "$BUILD" ] && [ -z "$(latest any)" ]; then
  echo "   no run started by the tag push; starting release.yml on $TAG by hand"
  gh workflow run release.yml --repo "$REPO" --ref "$TAG" -f "packages=$RUN"
fi
[ -n "$BUILD" ] || EVENT=any

echo "3/3 waiting for the release workflow's draft (checks every minute; android-sign waits for the owner's approval)"
until gh release view "$TAG" --repo "$REPO" >/dev/null 2>&1; do
  read -r id status conclusion <<< "$(latest $EVENT || true)" || true
  if [ "${status:-}" = completed ] && [ "${conclusion:-}" != success ]; then
    echo
    die "Release run $id ended: $conclusion. No draft was made; main and $TAG stay. Look at it (gh run view $id --repo $REPO), then: gh run rerun $id --failed --repo $REPO, and start this command again."
  fi
  sleep "${DRAFT_WAIT:-60}"; printf .
done; echo
gh release view "$TAG" --repo "$REPO" --json url,isDraft,assets --jq '.url, "  draft: \(.isDraft)", (.assets[] | "  \(.name)")'
echo "Draft ready. Check every package on its own platform, then: gh release edit $TAG --repo $REPO --draft=false"
