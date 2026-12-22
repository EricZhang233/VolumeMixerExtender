import assert from 'node:assert/strict';
import { existsSync, readFileSync } from 'node:fs';

const root = new URL('../', import.meta.url);
const read = path => readFileSync(new URL(path, root), 'utf8');
const workflow = read('.github/workflows/post_release.yml');
const AsyncFunction = Object.getPrototypeOf(async function () {}).constructor;
let checks = 0;
function check(name, action) {
  action();
  checks++;
  console.log('PASS ' + name);
}
function section(job) {
  const value = workflow.split(new RegExp(`\\r?\\n  ${job}:`))[1];
  assert.ok(value, 'missing job ' + job);
  return value.split(/\r?\n  [a-z_]+:/)[0];
}
function script(job) {
  const source = section(job).split(/script: \|\r?\n/)[1].split(/\r?\n/).map(line => line.slice(12)).join('\n');
  return new AsyncFunction('github', 'context', 'require', 'core', source);
}
check('release events run dotnet test before packaging', () => {
  const build = read('.github/workflows/build_release.yml');
  assert.match(section('build'), /uses: \.\/\.github\/workflows\/build_release\.yml/);
  assert.match(build, /if: github\.event_name == 'release'\s+shell: pwsh\s+run: dotnet test\s+- name: Build tagged sources and validate package/);
  assert.doesNotMatch(build, /^  (push|pull_request):/m);
  assert.doesNotMatch(workflow, /^  (push|pull_request):/m);
});
for (const [job, dependency] of [['build', 'prepare_release'], ['upload_asset', 'build'], ['publish_notes', 'upload_asset']]) {
  check(job + ' depends on ' + dependency, () => assert.match(section(job), new RegExp(`needs: ${dependency}\\r?\\n`)));
}
check('draft recovery covers release tests through the build job', () => {
  const failure = section('draft_failed_release');
  assert.match(failure, /needs: \[prepare_release, build, upload_asset, publish_notes\]/);
  for (const job of ['prepare_release', 'build', 'upload_asset', 'publish_notes']) {
    assert.ok(failure.includes(`needs.${job}.result != 'success'`));
  }
  assert.doesNotMatch(workflow, /needs\.validate|^  validate:/m);
});
check('packaging keeps test binaries out of the release build and verifies the payload', () => {
  const build = read('.github/scripts/build-release.ps1');
  assert.match(build, /-DBUILD_TESTING=OFF/);
  assert.match(build, /--config Release --clean-first --target vmex_setup_payload/);
  assert.match(build, /Payload differs from fresh build/);
  assert.match(build, /DiagnosticsPackageTests\.ps1/);
  assert.match(build, /DriverPackageTests\.ps1/);
  assert.doesNotMatch(build, /\bctest\b|vmex_tests|--self-test/);
});
check('release uploads Setup only and selects startup by default', () => {
  const config = read('installer/installer.yaml');
  assert.match(config, /^productId: VolumeMixerExtender\r?$/m);
  assert.match(config, /^startupScope: user\r?$/m);
  assert.match(config, /^startupMode: checked\r?$/m);
  assert.match(config, /^startupExecutable: vmex\.exe\r?$/m);
  assert.match(config, /^startupArguments: \['-autorun'\]\r?$/m);
  assert.ok(read('Core/AutostartEntry.h').includes('kValueName[] = L"VolumeMixerExtender"'));
  assert.match(config, /^tempSubdirectory: '\{publisher\}\\\{productName\}'\r?$/m);
  assert.match(config, /^defaultKeepData: false\r?$/m);
  assert.match(section('upload_asset'), /needs\.build\.outputs\.setup_name/);
  assert.doesNotMatch(section('upload_asset'), /package_name|\.zip/);
  assert.doesNotMatch(read('.github/scripts/build-release.ps1'), /\.zip|--target package/);
  assert.match(read('.github/workflows/promote_prerelease.yml'), /VolumeMixerExtender_Setup_\$\{version\}\.exe/);
});
check('normal configure defaults to tests disabled', () => assert.match(read('CMakeLists.txt'), /option\(BUILD_TESTING "[^"]+" OFF\)\s+include\(CTest\)/));
check('the distribution omits the removed command-line layer', () => {
  for (const path of ['CliProgram.cpp', 'CliService.cpp', 'CliService.h', 'Core/CliTypes.cpp', 'Core/CliTypes.h', 'Core/CommandRegistry.cpp', 'Core/CommandRegistry.h']) {
    assert.equal(existsSync(new URL(path, root)), false, path);
  }
  for (const path of ['CMakeLists.txt', 'Core/CMakeLists.txt', '.github/scripts/build-release.ps1']) {
    assert.doesNotMatch(read(path), /vmex_cli|CliProgram|CliService|CliTypes|CommandRegistry/);
  }
});
check('diagnostic messages are independent from UI localization', () => {
  assert.doesNotMatch(read('text.yaml'), /^log\./m);
  assert.doesNotMatch(read('Core/Logger.h') + read('Core/Logger.cpp'), /ITextResolver|SetResolver|WriteKey/);
  assert.doesNotMatch(read('Core/UpdateInstaller.cs'), /LoadText|GetManifestResourceStream|log\.update\./);
  assert.doesNotMatch(read('Components/updater/Updater.csproj'), /text\.yaml|EmbeddedResource/);
});
check('promotion retains release success, asset, age and blocking checks', () => {
  const promotion = read('.github/workflows/promote_prerelease.yml');
  for (const required of ["workflow_id: 'post_release.yml'", "latestRun.conclusion !== 'success'", "latestRun.status !== 'completed'", 'asset.size > 0', 'hoursSincePublish < 48', 'no-release|build-in-progress', 'block-release']) assert.ok(promotion.includes(required), required);
});

const release = { id: 17, tag_name: 'v1.2.3', published_at: '2026-10-01T00:00:00Z', draft: false };
const context = { repo: { owner: 'fixture', repo: 'fixture' }, payload: { release } };
const notes = 'Tagged title\r\nTagged notes\r\n';
for (const job of ['prepare_release', 'publish_notes', 'draft_failed_release']) {
  for (const scenario of ['success', 'republished', 'permission-error']) {
    let updates = [];
    let error;
    const github = { rest: { repos: {
      getRelease: async () => ({ data: { ...release, ...(scenario === 'republished' ? { published_at: '2026-10-02T00:00:00Z' } : {}) } }),
      updateRelease: async args => {
        if (scenario === 'permission-error') throw new Error('denied');
        updates.push(args);
        return { data: { ...release, draft: args.draft ?? false } };
      },
    } } };
    const requireFixture = name => {
      assert.equal(name, 'fs');
      return { readFileSync: () => notes };
    };
    try { await script(job)(github, context, requireFixture, { info() {} }); }
    catch (caught) { error = caught; }
    check(`${job} ${scenario}`, () => {
      assert.equal(Boolean(error), scenario === 'permission-error' || (scenario === 'republished' && job !== 'draft_failed_release'));
      assert.equal(updates.length, scenario === 'success' ? 1 : 0);
      if (scenario === 'success') {
        if (job === 'draft_failed_release') assert.equal(updates[0].draft, true);
        else if (job === 'prepare_release') {
          assert.equal(updates[0].body, '正在构建，稍后将在此显示更新日志和软件包\n\n[build-in-progress]');
          assert.equal(updates[0].name, undefined);
        } else {
          assert.equal(updates[0].name, 'Tagged title');
          assert.equal(updates[0].body, 'Tagged notes\r\n');
        }
      }
    });
  }
}
console.log(`${checks} checks passed.`);
