// Entirely mocked: no GitHub API, token, release or tag is touched by this test.
const assert = require('node:assert/strict');
const upload = require('../../.github/scripts/upload-release.cjs');
(async () => {
  const context = {eventName: 'release', ref: 'refs/tags/synthetic', repo: {owner: 'test', repo: 'test'},
    payload: {action: 'published', release: {id: 123, tag_name: 'synthetic'}}};
  let calls = [];
  const github = {paginate: async () => [], rest: {repos: {listReleaseAssets() {},
    uploadReleaseAsset: async value => calls.push(value)}}};
  const read = async name => { assert.equal(name, 'GBARunner3.zip'); return Buffer.from('synthetic'); };
  await upload({github, context}, read);
  assert.equal(calls.length, 1);
  assert.equal(calls[0].release_id, 123);
  assert.equal(calls[0].name, 'GBARunner3.zip');
  github.paginate = async () => [{name: 'GBARunner3.zip'}];
  await assert.rejects(upload({github, context}, read), /overwrite/);
  await assert.rejects(upload({github, context: {...context, eventName: 'push'}}, read), /published/);
  await assert.rejects(upload({github, context: {...context, ref: 'refs/tags/wrong'}}, read), /matching/);
  assert.equal(calls.length, 1);
  for (const tag of ['custom-v0.2.0', 'custom-v0.2.1', 'custom-v0.2.2', 'custom-v0.2.3']) {
    calls = [calls[0]];
    const stable = {...context, ref: `refs/tags/${tag}`, payload: {action: 'published',
      release: {id: 456, tag_name: tag, prerelease: false, draft: false}}};
    const name = 'GBARunner3-Custom.zip';
    const data = Buffer.from('tested binary package');
    const readStable = async path => { assert.equal(path, name); return data; };
    github.paginate = async () => [];
    await upload({github, context: stable}, readStable);
    assert.equal(calls.length, 2);
    assert.equal(calls[1].name, name);
    const digest = 'sha256:' + require('node:crypto').createHash('sha256').update(data).digest('hex');
    const existing = {name, size: data.length, state: 'uploaded', digest};
    github.paginate = async () => [existing];
    await upload({github, context: stable}, readStable);
    assert.equal(calls.length, 2);
    github.paginate = async () => [{...existing, digest: 'sha256:other'}];
    await assert.rejects(upload({github, context: stable}, readStable), /overwrite/);
    assert.equal(calls.length, 2);
  }
  console.log('PASS: existing-release upload and overwrite/event/tag guards (mocked)');
})();
