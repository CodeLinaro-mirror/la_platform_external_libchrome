---
name: libchrome-uprev
description: >-
  Exclusively for upreving `external/libchrome` in Android (main and tm-arc branches) against upstream ChromeOS/Chromium revisions mirrored in Android Gerrit. Covers upstream commit selection from goog/upstream-main (prompting user for time delta, default ~1 month), branch creation with revision naming, patching, ARCVM Betty VM validation via crosfleet, full image compilation on main to verify downstream clients, updating UPREV_NOTES, uploading as WIP with Hidehiko Abe as reviewer (preventing random lint reviewers and premature emails), Treehugger presubmit monitoring, infra retry handling, and transitioning the CL out of WIP once presubmit passes. Do NOT use this skill for general Android development, standalone bug fixes, or any other use cases.
---

# external/libchrome Uprev Runbook & Guidelines

> [!IMPORTANT]
> **Scope**: This skill is strictly and exclusively intended for the **`external/libchrome` uprev workflow** in Android. It is **not useful or applicable for any other use cases**, general Android development, standalone bug fixing, or other projects.

This skill documents the end-to-end process for upreving `external/libchrome` in Android against the upstream ChromeOS/Chromium revisions mirrored in Android Gerrit, testing across Android and ARC environments, verifying full system image builds and client projects, updating documentation, uploading changes as WIP with designated reviewers, driving presubmit verification, and publishing the CL for review once green.

---

## 1. Core Principles & Safety Rules

1. **Repo Branching & Upload Workflow (Never Use `git push`)**:
   * **Always use `repo start` and `repo upload`**. Never use direct `git push`.
   * **Branch Naming**: The branch name provided to `repo start` **must contain the target revision number** (e.g. `uprev-r584422`).
   * **Uniform Branch Name Across Projects**: Use the **exact same branch name** across all touched repositories (`external/libchrome` and any companion client repositories needing fixes) so that `repo upload` processes them cohesively.

2. **Upload as WIP with Reviewer (`--wip --re=hidehiko@google.com`)**:
   * **Always upload the CL as Work-in-Progress (WIP) with the reviewer attached**:
     ```bash
     repo upload --wip --re=hidehiko@google.com --cbr .
     ```
   * **Why WIP?** It suppresses email notifications to the reviewer while tests are running, so they are not spammed prematurely.
   * **Why add the reviewer immediately?** If a CL has no assigned reviewer, the Android `AyeAye` lint bot will automatically assign an arbitrary/random file owner as reviewer. Setting `--re=hidehiko@google.com` prevents this.

3. **Upstream Source & Mirroring**:
   * Upstream ChromeOS/Chromium libchrome is mirrored directly to Android Gerrit under the `upstream-main` branch (`goog/upstream-main` on `sso://googleplex-android/platform/external/libchrome`).
   * When selecting the next uprev target commit, inspect and select commits from `goog/upstream-main`.
   * **ChromeOS Uprev Priority**: If there is a ChromeOS-side libchrome uprev commit nearby (e.g. `Automated commit: libchrome r... uprev` or `libchrome: uprev to r...`), choose that exact ChromeOS uprev commit instead of the Chromium filtered tree.
   * **Do Not Use `libchrome_tools`**: All tools and scripts in `libchrome_tools` (e.g., `libchrome_tools/update_libchrome.py`, `libchrome_tools/uprev/*`) are exclusively for ChromeOS libchrome uprevs and should not be used for Android libchrome uprevs.
   * **Diff with Upstream at Every Stage**: At every stage of the uprev (merge resolution, patching, build adaptation), carefully diff HEAD vs upstream (`git diff <new_upstream_commit>`) and compare with ToT(main) vs previous upstream (`git diff <prev_upstream_commit>..<prev_tot_main>`) to ensure there are no accidental additions, omissions, or deletions.
   * **No Meaningless Formatting Changes**: Ensure there are no meaningless changes (e.g. extraneous newlines, different indentation, whitespace or reformatting) when resolving conflicts and comparing diffs with upstream. Keep the diff minimal and faithful.
   * **Minimal Upstream Divergence**: The overarching goal is to make sure divergence with upstream is kept minimal while still ensuring Android libchrome compiles, tests pass, and works correctly.

4. **Uprev Increment / Time Delta Policy**:
   * Always check the latest uprev entry in `UPREV_NOTES` to find the previous upstream commit date and revision number.
   * **Ask the user** roughly how many days (by commit date on original `chromium/src`) to advance forward for the uprev. The **default increment is roughly 1 month** (~30 days).

5. **Full System Image & Fixing Client Projects on `main` vs `tm-arc`**:
   * Libchrome and libmojo are core dependencies across the Android platform.
   * On `main`, always compile the **full system image** locally (`m`) across target devices (e.g. `aosp_cf_x86_64_phone-trunk_staging-userdebug` and `aosp_caiman-trunk_staging-userdebug`) in addition to module targets (`libchrome`, `libmojo`, `libchrome_test`).
   * **Fix Client Projects Instead of Adding Shims**: When upstream refactors or deprecates APIs, **never add or retain non-upstream compatibility shims, wrapper constructors, or custom operator overloads in `external/libchrome`**.
     - **On `main`**: Start the exact same uprev branch in the affected client repository (`repo start uprev-r<rev> <client_path>`), fix the client code (e.g. updating `external/libbrillo` to pass `task_runner()` to `base::FileDescriptorWatcher`), and upload companion CLs together.
     - **Atomic Presubmit via Gerrit Topic**: Ensure all companion CLs on `main` share the exact same Gerrit Topic (`topic: uprev-r<rev>`). This ensures Treehugger presubmit checks out and tests all interrelated CLs atomically together in a single test batch (unless a client fix is already independently proven to be backward-compatible with before-uprev libchrome).
     - **On `tm-arc`**: Fix ARC-specific client repositories locally (e.g. `vendor/google_arc/...`), verify against full ARC image builds and Tast tests, and thoroughly record the required client changes in `UPREV_NOTES`.

6. **Modern C++ & Clang Compatibility**:
   * **C++20 Aggregate Initialization**: If upstream structs are initialized using C++20 designated initializers (`Settings{.foo = bar}`), ensure those structs remain standard C++ aggregates (remove user-declared default/move constructors and `DISALLOW_COPY_AND_ASSIGN`).
   * **Clang `-Wfinal-dtor-non-final-class`**: Ensure classes with `final` destructors are marked `final` at the class level (`class Foo final`), or remove the non-virtual `final` specifier on the destructor.

7. **Gerrit `Change-Id` Preservation**:
   * Whenever modifying a local commit (via `git commit --amend`), **always ensure the existing `Change-Id` is kept** rather than stripped or regenerated.
   * Modifying commit messages or amending patches must preserve the original `Change-Id` hook output.

8. **Single Leased VM Safety Rule**:
   * At any time, **ensure you only have ONE leased VM** to avoid port collisions on `127.0.0.1:9333` and running tests on the wrong VM via the `vmlab` SSH alias.
   * Check active leases with `crosfleet vm leases`.
   * If a lease is already active or stale, abandon it with `crosfleet vm abandon` before leasing a new one.

9. **Resource Clean-up Upon Upload**:
   * Immediately after uploading the CL to Gerrit (or when VM testing is complete), **abandon the leased VM via `crosfleet vm abandon` and terminate any tunnel processes**.

10. **Infra Failure Retry Policy**:
    * Treehugger presubmit may encounter infrastructure flakes (such as `CLIENT_JR_JOB_HAS_ALLOC_FAIL_TEST`, `ARTIFACT_NOT_FOUND`, or test runner timeouts).
    * If presubmit fails (`Presubmit-Verified: -1`), inspect the failure log:
      * If the failure is a known retriable infra issue, re-vote `Presubmit-Ready: +1` with a descriptive message.
      * If the failure is a true code/compilation/test regression, reproduce and fix locally, test, amend commit (keeping `Change-Id`), re-upload via `repo upload`, and re-trigger presubmit.

11. **Skill Source of Truth & Isolated Clone Setup (`libchrome/`)**:
    * **Workspace Layout**: In a typical multi-checkout workspace containing:
      - `main/` (full Android checkout on `main` branch)
      - `tm-arc/` (full Android checkout on `tm-arc` branch)
      - `libchrome/` (isolated `platform/external/libchrome` git clone at workspace root)
    * **Always Respect Skills in `libchrome/`**: Always use and read the skill documentation from `libchrome/.gemini/skills/libchrome-uprev/SKILL.md` as the single source of truth, **never** `{main,tm-arc}/external/libchrome/.gemini/skills/`.
    * **Sync & Rebase to ToT**: Always sync and rebase the isolated `libchrome` checkout to ToT (`git fetch origin main && git rebase origin/main`) before reading or modifying skills to reflect the latest knowledge.
    * **Gerrit `commit-msg` Hook**: Ensure the Gerrit commit-msg hook is installed in the isolated `libchrome` clone:
      ```bash
      f=`git rev-parse --git-dir`/hooks/commit-msg ; mkdir -p $(dirname $f) ; curl -Lo $f https://gerrit-review.googlesource.com/tools/hooks/commit-msg ; chmod +x $f
      ```
    * **When Updating Skills**:
      - Self-updates **must always be applied to `libchrome/`**.
      - **If previous update CL is not merged (in review)**: Fetch and check out the CL branch, amend the previous commit (`git commit --amend`), **strictly preserve the existing `Change-Id`**, and push a new patch set (`git push origin HEAD:refs/for/main`).
      - **If previous update CL is already merged**: Sync and rebase to ToT, create a new branch/commit with a new Change-Id, and upload.
      - **Do NOT Commit Skill Changes with Uprev CLs**: Never include `.gemini/` files in the uprev Gerrit CL commits on `main` or `tm-arc`. Skill updates live exclusively as independent CLs managed in the isolated `libchrome` repository.

12. **Self-Updating Skills Policy**:
    * **Proactive & Generic Workflow Capture**: When new reusable procedures, tools, commands, or generic troubleshooting workflows (e.g., retrieving presubmit logs via `fetch_artifact`, VM testing procedures, branch setup rules, aggregate initialization rules) are discovered during uprevs or presubmit triage, proactively self-update the skill file in the isolated `libchrome` clone.
    * **Avoid One-Time Bug Specifics**: Keep the skill generic, clean, and procedural. Do not add one-time detailed code fixes, specific class names, or ephemeral compiler error details that normal local builds, tests, and presubmit triage naturally detect and locate.
    * **Continuous Refinement**: If any instruction in this runbook conflicts with real-world practices, is outdated, or lacks important workflow context, refine the skill file immediately.

---

## 2. End-to-End Workflow

### Step 1: Upstream Identification, Delta Selection & Starting Repo Branch

1. **Check Current Base**:
   * Read top entry in `external/libchrome/UPREV_NOTES` to identify the current base Chromium revision and original commit date.
2. **Determine Target Delta**:
   * Ask the user roughly how many days (by commit date on original `chromium/src`) to advance forward. Default is roughly **1 month** (~30 days).
3. **Inspect Mirrored Upstream Commits**:
   * Fetch and locate the candidate commit on `goog/upstream-main` matching the target date/revision delta:
     ```bash
     git fetch goog upstream-main
     git log --since="<start_date>" --until="<target_date>" goog/upstream-main
     ```
   * **Note**: If there is a ChromeOS-side libchrome uprev commit nearby, select that exact ChromeOS uprev commit instead of the Chromium filtered tree.
   * **Note**: Do not use `libchrome_tools` scripts (they are for ChromeOS uprevs).
   * Extract the target revision number (e.g. `r584422` or `r601399`) and commit hash.
4. **Start Repo Branch with Revision Number**:
   * Create the branch across `external/libchrome` (and any client projects if needed):
     ```bash
     repo start uprev-r584422 .
     ```
5. **Apply Upstream Code Changes & Merge Resolution**:
   * Apply changes from the selected commit on `goog/upstream-main` (e.g., via `git merge --no-commit <upstream_commit>`).
   * Resolve conflicts by carefully checking local Android adaptations.
   * **Diff with upstream at every stage**: Diff against the new upstream commit (`git diff <new_upstream_commit>`) and compare with the previous divergence (`git diff <prev_upstream_commit>..<prev_tot>`) to ensure no accidental additions, missing files, or unintended deletions.
6. **Update `Android.bp`**:
   * Only add new source files or modules introduced by upstream if it does not work without it. Keep built sources minimal.
   * Remove references to deleted or obsolete upstream source files.
   * **Be Cautious with `whole_static_libs` vs `static_libs`**:
     - Prefer standard `static_libs` or `shared_libs` by default to avoid binary bloat and potential duplicate symbol collisions (ODR violations) in client modules.
     - Only use `whole_static_libs` (e.g. for `libevent`) when `libchrome` code directly references symbols from that dependency AND downstream modules statically link `libchrome` (e.g. `static_libs: ["libchrome"]` in recovery/vendor binaries like `libzucchini`) without explicitly linking the transitive dependency, causing unresolved symbol link errors.
     - When using `whole_static_libs`, always add an explanatory comment in `Android.bp` documenting the rationale and affected downstream consumers.
7. **Clean Up Obsolete Files**:
   * Remove obsolete or unsupported legacy scripts if deleted upstream (e.g., SyzyASan/Syzygy binaries scripts).

---

### Step 2: Local Compilation & Full Image Build (`main` Branch)

In the Android checkout root (`$ANDROID_BUILD_TOP`):

1. Initialize build environment:
   ```bash
   source build/envsetup.sh
   lunch aosp_cf_x86_64_phone-trunk_staging-userdebug
   ```
2. Build libchrome and unit test targets:
   ```bash
   m libchrome libmojo libchrome-crypto libchrome_test
   ```
3. **Build the Full System Image on `main` to verify client projects**:
   ```bash
   m
   ```
   * *If any client project fails to compile due to libchrome API changes, start the same branch name (`repo start uprev-r584422 <client_project_path>`), fix the code, and commit.*
4. Test alternative device architecture (e.g., Caiman / ARM64):
   ```bash
   lunch aosp_caiman-trunk_staging-userdebug
   m libchrome libmojo libchrome-crypto libchrome_test
   m
   ```

---

### Step 3: ARC & VM Verification (`tm-arc` Branch / ChromeOS VM)

When changes need validation on ARC (`tm-arc`):

1. **Setup Branch and Merge Upstream in `tm-arc`**:
   * Do NOT `reset --hard` to the `main` uprev commit, because `tm-arc` has its own branch differences and does not submit to Gerrit.
   * In `tm-arc/external/libchrome`, create the new uprev branch based on the previous uprev branch:
     ```bash
     repo start uprev-r<new_rev> .
     git reset --hard uprev-r<prev_rev>
     ```
   * Merge the same upstream commit:
     ```bash
     git merge --no-commit <upstream_commit>
     ```
   * Resolve any conflicts (re-using recorded resolutions or adapting for `tm-arc`), adapt `Android.bp` as needed, and commit.

2. **Build Full ARC System Image in `tm-arc` checkout**:
   ```bash
   source build/envsetup.sh
   lunch bertha_x86_64-userdebug
   m
   ```
3. **Lease Betty VM via `crosfleet`**:
   * Ensure no other VM is currently leased:
     ```bash
     crosfleet vm leases
     ```
   * Lease VM (e.g. for Betty ARC-T):
     ```bash
     crosfleet vm lease -board betty-arc-t -minutes 60
     ```
4. **Start Tunnel via `crosfleet vm tunnel`**:
   * Run the tunnel process (e.g. in the background):
     ```bash
     crosfleet vm tunnel
     ```
   * **SSH Configuration & Alias**:
     * Check `~/.ssh/config` for the `vmlab` alias (configured for `127.0.0.1:9333` using identity `~/.ssh/testing_rsa`).
     * Direct SSH command: `ssh vmlab` or `ssh -p 9333 -i ~/.ssh/testing_rsa root@127.0.0.1`.
5. **Deploy Built Images via `push_to_device.py`**:
   * In the `tm-arc` checkout with `lunch bertha_x86_64-userdebug` active (using `vmlab` alias and `--force` to skip prompts):
     ```bash
     python3 tools/vendor/google_prebuilts/arc/push_to_device.py --force vmlab
     ```
6. **Run Selected Tast Integration Tests**:
   * Run the selected ARCVM Tast test suite against the target:
     ```bash
     tast run -build=false -keyfile ~/.ssh/testing_rsa \
       -remoterunner <chromeos_root>/chroot/usr/bin/remote_test_runner \
       -remotebundledir <chromeos_root>/chroot/usr/libexec/tast/bundles/remote \
       -remotedatadir <chromeos_root>/chroot/usr/share/tast/data \
       vmlab \
       arc.Boot.vm \
       arc.StartStop.vm \
       arc.ADBValidity.vm \
       arc.BuildProperties.vm \
       arc.CheckAndroidVersion.vm \
       arc.Clipboard.vm \
       arc.Downloads.vm \
       arc.Drivefs.vm \
       arc.Optin.vm \
       arc.IntentForward.vm \
       arc.Notification.vm \
       arc.SettingsBridge.vm \
       arc.GuestPlayStore.vm
     ```
7. **Release Lease & Clean Up**:
   * Terminate the `crosfleet vm tunnel` process.
   * Abandon the VM lease:
     ```bash
     crosfleet vm abandon
     ```

---

### Step 4: Updating `UPREV_NOTES`

Document the uprev in `external/libchrome/UPREV_NOTES`:
* Always place the **newer uprev at the top** of `UPREV_NOTES` (reverse chronological).
* Use the format:
  ```markdown
  ## <Chromium/ChromeOS Version / Commit> (e.g., Chromium r584422, commit 17eac9139e5e275af3eb6158359a0374d5e8310c)
  - Date: <Work Date, e.g., Aug 12, 2026>
  - Upstream Base: <Link or commit info from upstream-main>
  - Changes:
    - Summary of core changes (e.g., base/memory, base/task, base/values changes).
    - Android adaptations in Android.bp.
  - Verification & Status:
    - tm-arc: Selected Tast tests run on Betty VM (<test results>).
    - main: Full image built locally; relying on Android Treehugger presubmit across all targets.
  ```

---

### Step 5: Committing & Uploading as WIP with Reviewer

1. **Commit Message Format**:
   ```text
   libchrome: Uprev to Chromium upstream <rev> (<short_hash>)

   <Detailed summary of upstream commit and changes>

   Bug: 544565292
   Test: m libchrome libmojo libchrome-crypto libchrome_test
   Test: (Optional) tast run on betty VM: arc.Boot.vm, ...
   Change-Id: <Change-Id>
   ```
2. **Upload as WIP with Reviewer**:
   * Upload using `repo upload --wip --re=hidehiko@google.com --cbr .`:
     ```bash
     repo upload --wip --re=hidehiko@google.com --cbr .
     ```
   * *(WIP suppresses review emails; `--re=hidehiko@google.com` prevents the lint bot from assigning a random reviewer.)*

---

### Step 6: Presubmit Workflow & Publishing for Review

1. **Trigger Treehugger Presubmit (Atomic Multi-CL Topics)**:
   * If companion client CLs are uploaded together under the same topic (`topic: uprev-r<rev>`), vote `Presubmit-Ready: +1` on **all CLs in the topic** so Treehugger evaluates them together in a single unified workplan:
     ```bash
     for change in <cl1> <cl2> ...; do
       gob-curl -X POST -H "Content-Type: application/json" \
         -d '{"labels": {"Presubmit-Ready": 1}}' \
         "https://googleplex-android-review.git.corp.google.com/a/changes/${change}/revisions/current/review"
     done
     ```

2. **Monitor Presubmit Status**:
   * Query change details:
     ```bash
     gob-curl "https://googleplex-android-review.git.corp.google.com/a/changes/<change_id>/detail"
     ```
   * Inspect `Presubmit-Verified` label across participating CLs:
     * `+1` / `+2`: Presubmit passed (all builds succeeded, tests passed with 0 regressions).
     * `-1` / `-2`: Presubmit failed.

3. **Handle Failures**:
   * **Inspect Failure Logs with `fetch_artifact`**:
     * If presubmit fails on a target (e.g. `cf_x86_64_desktop-trunk_staging-userdebug`), fetch the logs using:
       ```bash
       /google/data/ro/projects/android/fetch_artifact --bid <workplan_build_id> --target <target> "logs/*" <dest_dir>
       ```
     * Read `build_error.log` / `build.log` to identify the exact compiler or linker failure.
   * If failure is retriable infra (e.g., `CLIENT_JR_JOB_HAS_ALLOC_FAIL_TEST`, `ARTIFACT_NOT_FOUND`):
     ```bash
     gob-curl -X POST -H "Content-Type: application/json" \
       -d '{"labels": {"Presubmit-Ready": 1}, "message": "Retry presubmit: previous run failed due to infra error."}' \
       "https://googleplex-android-review.git.corp.google.com/a/changes/<change_id>/revisions/current/review"
     ```
   * If failure is a build/test bug:
     * Fix in code / `Android.bp` or client projects.
     * Build locally (`m`) to verify.
     * `git commit --amend` (keep `Change-Id`).
     * `repo upload --wip --cbr .` (or `repo upload --wip`).
     * Re-vote `Presubmit-Ready: +1` on all CLs sharing the topic.

4. **Mark as Ready for Review (Exit WIP)**:
   * Once presubmit passes (`Presubmit-Verified: +1` or `+2`), mark all changes in the topic as ready for review:
     ```bash
     for change in <cl1> <cl2> ...; do
       gob-curl -X POST "https://googleplex-android-review.git.corp.google.com/a/changes/${change}/ready"
     done
     ```
   * This sends out review notifications to Hidehiko Abe only when all companion CLs are fully verified and green.
