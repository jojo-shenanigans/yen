import re
from version import version
from pathlib import Path

skill = Path('skills/yen/SKILL.md').read_text()
assert re.match(r'^---\nname: yen\ndescription: [^\n]{1,1024}\n---\n', skill)
assert f"target {version} and schema 1" in skill
assert len(skill.splitlines()) < 500
for doc in [*Path('.').glob('*.md'), *Path('docs').glob('*.md'),
            *Path('skills').rglob('*.md'), *Path('.github').glob('*.md')]:
    text = doc.read_text(encoding='utf-8')
    assert text.strip() and text.count('```') % 2 == 0
    for link in re.findall(r'\]\(([^)]+)\)', text):
        if not link.startswith(('https://', 'mailto:')):
            assert (doc.parent/link).is_file(), (doc,link)
for workflow in Path('.github/workflows').glob('*.y*ml'):
    text = workflow.read_text()
    for action in re.findall(r'uses: (\S+)', text):
        assert action == './.github/workflows/ci.yml' or re.fullmatch(r'[\w./-]+@[a-f0-9]{40}', action), action
    runners = re.findall(r'^\s*runs-on:\s*(.+)$', text, re.MULTILINE)
    assert runners and all(runner.startswith('ubuntu-') for runner in runners), workflow
    if workflow.stem in ('ci', 'codeql'):
        expected = 'permissions:\n  contents: read\n'
        if workflow.stem == 'codeql':
            expected += '  security-events: write\n'
        assert re.search(re.escape(expected) + r'^[a-z-]+:', text, re.MULTILINE), workflow
        assert len(re.findall(r'^\s*permissions:', text, re.MULTILINE)) == 1, workflow
