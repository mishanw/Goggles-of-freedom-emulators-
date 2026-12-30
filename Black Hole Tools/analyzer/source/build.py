# SPDX-License-Identifier: MIT
# Joins the parts into the page one folder up.
import pathlib
d = pathlib.Path(__file__).resolve().parent
r = lambda n: (d / n).read_text(encoding='utf-8')
js = "'use strict'\n" + r('core.js').replace("'use strict'\n", '', 1) + r('telemetry.js') + r('radio.js') + r('glue.js')
page = r('shell.html').replace('<!--RADIO-->', r('radio.html')).replace('<!--TELE-->', r('telemetry.html')).replace('/*JS*/', js)
(d.parent / 'Black Hole Analyzer.html').write_text(page, encoding='utf-8', newline='\n')
