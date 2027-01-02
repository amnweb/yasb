// The changes of a stable release, from the commits since the release before it.
const { execFileSync } = require('child_process');

const SECTIONS = [
  { types: ['feat', 'feature'], label: 'New Features' },
  { types: ['fix', 'bugfix'], label: 'Bugfixes' },
  { types: ['improvements', 'enhancement'], label: 'Improvements' },
  { types: ['perf'], label: 'Performance Improvements' },
  { types: ['build', 'ci'], label: 'Build System' },
  { types: ['refactor'], label: 'Refactors' },
  { types: ['doc', 'docs'], label: 'Documentation Changes' },
  { types: ['test', 'tests'], label: 'Tests' },
  { types: ['style'], label: 'Code Style Changes' },
  { types: ['chore'], label: 'Chores' },
  // Also for every type that isn't here
  { types: ['other'], label: 'Other Changes' },
];

const git = (...args) => execFileSync('git', args, { encoding: 'utf8', maxBuffer: 64 * 1024 * 1024 }).trim();

// Returns the range of commits, all of them with their descriptions, and the list of changes in Markdown.
module.exports = (version, repository) => {
  const tags = git('tag', '--list', 'v*', '--sort=-version:refname').split('\n');
  const previous = tags.find((tag) => tag && tag !== `v${version}`);
  const from = previous ? `${previous}..HEAD` : 'HEAD';

  const sections = new Map(SECTIONS.map(({ label }) => [label, []]));
  for (const line of git('log', from, '--pretty=format:%H|%s').split('\n').filter(Boolean)) {
    const hash = line.slice(0, line.indexOf('|'));
    const subject = line.slice(line.indexOf('|') + 1);
    if (subject.startsWith('chore(schema):') || subject.startsWith('chore(version):')) continue;

    const [prefix, type] = subject.match(/^([a-zA-Z]+)(?:\([^)]+\))?!?: /) ?? ['', 'other'];
    const section = SECTIONS.find(({ types }) => types.includes(type.toLowerCase())) ?? SECTIONS.at(-1);
    const url = `https://github.com/${repository}/commit/${hash}`;
    sections.get(section.label).push(`- ${subject.slice(prefix.length)} ${url}`);
  }

  return {
    range: previous ? `${previous}..v${version}` : 'HEAD',
    commits: git('log', from, '--pretty=format:- %s (%h)%n%b%n----'),
    changes: [...sections]
      .filter(([, changes]) => changes.length)
      .map(([label, changes]) => `### ${label}\n${changes.join('\n')}\n`)
      .join('\n')
      .trim(),
  };
};
