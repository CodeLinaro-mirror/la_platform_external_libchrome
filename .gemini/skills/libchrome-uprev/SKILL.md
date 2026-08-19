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

4. **Uprev Increment / Time Delta Policy**:
   * Always check the latest uprev entry in `UPREV_NOTES` to find the previous upstream commit date and revision number.
   * **Ask the user** roughly how many days (by commit date on original `chromium/src`) to advance forward for the uprev. The **default increment is roughly 1 month** (~30 days).

5. **Full System Image & Client Verification on `main`**:
   * Libchrome and libmojo are core dependencies across the Android platform.
   * On `main`, always compile the **full system image** locally (`m`) across target devices (e.g. `aosp_cf_x86_64_phone-trunk_staging-userdebug` and `aosp_caiman-trunk_staging-userdebug`) in addition to module targets (`libchrome`, `libmojo`, `libchrome_test`).
   * Full image builds allow you to detect API breakages in downstream client projects early. If client projects break due to upstream API updates or deprecations, fix the client repositories on the same `repo start` branch and upload companion CLs together.

6. **Gerrit `Change-Id` Preservation**:
   * Whenever modifying a local commit (via `git commit --amend`), **always ensure the existing `Change-Id` is kept** rather than stripped or regenerated.
   * Modifying commit messages or amending patches must preserve the original `Change-Id` hook output.

7. **Single Leased VM Safety Rule**:
   * At any time, **ensure you only have ONE leased VM** to avoid port collisions on `127.0.0.1:9333` and running tests on the wrong VM via the `vmlab` SSH alias.
   * Check active leases with `crosfleet vm leases`.
   * If a lease is already active or stale, abandon it with `crosfleet vm abandon` before leasing a new one.

8. **Resource Clean-up Upon Upload**:
   * Immediately after uploading the CL to Gerrit (or when VM testing is complete), **abandon the leased VM via `crosfleet vm abandon` and terminate any tunnel processes**.

9. **Infra Failure Retry Policy**:
   * Treehugger presubmit may encounter infrastructure flakes (such as `CLIENT_JR_JOB_HAS_ALLOC_FAIL_TEST`, `ARTIFACT_NOT_FOUND`, or test runner timeouts).
   * If presubmit fails (`Presubmit-Verified: -1`), inspect the failure log:
     * If the failure is a known retriable infra issue, re-vote `Presubmit-Ready: +1` with a descriptive message.
     * If the failure is a true code/compilation/test regression, reproduce and fix locally, test, amend commit (keeping `Change-Id`), re-upload via `repo upload`, and re-trigger presubmit.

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
   * Extract the target revision number (e.g. `r584422`) and commit hash.
4. **Start Repo Branch with Revision Number**:
   * Create the branch across `external/libchrome` (and any client projects if needed):
     ```bash
     repo start uprev-r584422 .
     ```
5. **Apply Upstream Code Changes**:
   * Apply changes from the selected commit on `goog/upstream-main`.
6. **Update `Android.bp`**:
   * Only add new source files or modules introduced by upstream if it does not work without it. Keep built sources minimal.
   * Remove references to deleted or obsolete upstream source files.
   * Adjust compiler flags, include directories, and dependencies (e.g., `libchrome-crypto`, `libmojo`, `libevent`, `modp_b64`).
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

1. **Build Full ARC System Image in `tm-arc` checkout**:
   ```bash
   source build/envsetup.sh
   lunch bertha_x86_64-userdebug
   m
   ```
2. **Lease Betty VM via `crosfleet`**:
   * Ensure no other VM is currently leased:
     ```bash
     crosfleet vm leases
     ```
   * Lease VM (e.g. for Betty ARC-T):
     ```bash
     crosfleet vm lease -board betty-arc-t -minutes 60
     ```
3. **Start Tunnel via `crosfleet vm tunnel`**:
   * Use the crosfleet tunnel setup helper to establish connectivity to the leased VM:
     ```bash
     crosfleet vm tunnel
     ```
     *(If only one lease is active, `crosfleet vm tunnel` automatically selects it.)*
4. **Deploy Images & Run Selected Tast Integration Tests**:
   * Run the selected ARCVM Tast test suite:
     ```bash
     tast run 127.0.0.1:9333 \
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
5. **Release Lease & Clean Up**:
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
   libchrome: Uprev to ChromeOS upstream <rev> (<short_hash>)

   <Detailed summary of upstream commit and changes>

   Bug: <Bug-ID>
   Test: m libchrome libmojo libchrome_test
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

1. **Trigger Treehugger Presubmit**:
   ```bash
   gob-curl -X POST -H "Content-Type: application/json" \
     -d '{"labels": {"Presubmit-Ready": 1}}' \
     "https://googleplex-android-review.git.corp.google.com/a/changes/<change_id>/revisions/current/review"
   ```

2. **Monitor Presubmit Status**:
   * Query change details:
     ```bash
     gob-curl "https://googleplex-android-review.git.corp.google.com/a/changes/<change_id>/detail"
     ```
   * Inspect `Presubmit-Verified` label:
     * `+1` / `+2`: Presubmit passed.
     * `-1` / `-2`: Presubmit failed.

3. **Handle Failures**:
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
     * Re-vote `Presubmit-Ready: +1`.

4. **Mark as Ready for Review (Exit WIP)**:
   * Once presubmit passes (`Presubmit-Verified: +2`), mark the CL as ready for review:
     ```bash
     gob-curl -X POST "https://googleplex-android-review.git.corp.google.com/a/changes/<change_id>/ready"
     ```
   * This sends out review notification to Hidehiko Abe only when the CL is fully verified and green.
