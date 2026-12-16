// Called only for an already-published release. Never creates or replaces one.
module.exports = async ({github, context}, readFile = require('node:fs/promises').readFile) => {
  const release = context.payload.release;
  if (context.eventName !== 'release' || context.payload.action !== 'published' ||
      !release?.id || context.ref !== `refs/tags/${release.tag_name}`) {
    throw new Error('Expected an existing published release and matching tag');
  }
  const verifiedRelease = ['custom-v0.2.0', 'custom-v0.2.1', 'custom-v0.2.2', 'custom-v0.2.3'].includes(release.tag_name);
  const name = verifiedRelease ? 'GBARunner3-Custom.zip' : 'GBARunner3.zip';
  const assets = await github.paginate(github.rest.repos.listReleaseAssets, {
    ...context.repo, release_id: release.id, per_page: 100,
  });
  const existing = assets.find(asset => asset.name === name);
  const data = await readFile(name);
  if (existing) {
    if (verifiedRelease) {
      const sha = require('node:crypto').createHash('sha256').update(data).digest('hex');
      if (existing.state === 'uploaded' && existing.size === data.length && existing.digest === `sha256:${sha}`) return;
    }
    throw new Error('Refusing to overwrite an existing release asset');
  }
  await github.rest.repos.uploadReleaseAsset({
    ...context.repo, release_id: release.id, name, data,
    headers: {'content-type': 'application/zip', 'content-length': data.length},
  });
};
