import pathlib
H=pathlib.Path(__file__).parent
(H.parent/'Goggles Input Analyzer.html').write_text((H/'page.html').read_text().replace('/*CORE*/',(H/'core.js').read_text().replace("if (typeof module !== 'undefined') module.exports = Core\n",'')))
