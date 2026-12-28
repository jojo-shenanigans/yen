import re
from pathlib import Path

skill = Path('skills/yen/SKILL.md').read_text()
assert re.match(r'^---\nname: yen\ndescription: [^\n]{1,1024}\n---\n', skill)
assert len(skill.splitlines()) < 500
for doc in [Path('README.md'),Path('AGENTS.md'),Path('SECURITY.md'),*Path('docs').glob('*.md'),*Path('skills').rglob('*.md')]:
    text = doc.read_text(encoding='utf-8')
    assert text.strip() and text.count('```') % 2 == 0
    for link in re.findall(r'\]\(([^)]+)\)', text):
        if not link.startswith('https://'):
            assert (doc.parent/link).is_file(), (doc,link)
