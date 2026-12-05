"""Map the actual legacy Hello Runtime example onto native host components.

Keep its manifest, command/settings/storage logic and window handshake. This
produces loose example resources, not an installed extension or release package.
"""
import argparse
from pathlib import Path


def once(source, old, new):
    if source.count(old) != 1:
        raise ValueError(f'Hello Runtime source anchor drifted: {old}')
    return source.replace(old, new, 1)


def convert(source, output):
    runtime = (source / 'runtime.html').read_text(encoding='utf-8')
    runtime = once(runtime, "presentation: 'dialog', title:",
                   "presentation: 'dialog', component: 'form', title:")
    page = (source / 'window.html').read_text(encoding='utf-8')
    script = page.split('<script>', 1)[1].split('</script>', 1)[0]
    script = once(script, "const ready =", """let greeting = '正在连接 / Connecting…';
  const render = () => moonsprite.window.postMessage({type: 'ui-state', nodes: [
    {id: 'greeting', type: 'message', label: greeting},
    {id: 'close', type: 'button', label: '关闭 / Close', action: {type: 'hello-close'}}
  ]});
  const ready ="""
    )
    script = once(script, "if (message?.type === 'hello-ping')", "if (message?.type === 'hello-close') { moonsprite.window.close().catch(console.error); return; }\n    if (message?.type === 'hello-ping')")
    script = once(script, "if (message?.type === 'greeting') document.getElementById('greeting').textContent = String(message.text);",
                   "if (message?.type === 'greeting') { greeting = String(message.text); render().catch(console.error); }")
    script = once(script, "  document.getElementById('close').onclick = () => moonsprite.window.close().catch(console.error);\n", '')
    script = once(script, '  ready().catch(console.error);', '  render().then(ready).catch(console.error);')
    output.mkdir(parents=True, exist_ok=True)
    (output / 'manifest.json').write_bytes((source / 'manifest.json').read_bytes())
    (output / 'runtime.html').write_text(runtime, encoding='utf-8')
    (output / 'window.html').write_text('<!doctype html>\n<meta charset="utf-8">\n<script>\n' + script + '\n</script>\n', encoding='utf-8')


if __name__ == '__main__':
    parser = argparse.ArgumentParser()
    parser.add_argument('--source', type=Path, required=True)
    parser.add_argument('--output', type=Path, required=True)
    args = parser.parse_args()
    convert(args.source, args.output)
