#!/usr/bin/env python3
import sys

html_file = open('web_page.html', 'r', encoding='utf-8')
html_content = html_file.read()
html_file.close()

# Escape the string for C
html_escaped = html_content.replace('\\', '\\\\').replace('"', '\\"').replace('\n', '\\n')

c_content = '''#include <string.h>

const char web_page_html[] = "''' + html_escaped + '''";
'''

output_file = open('web_page.c', 'w', encoding='utf-8')
output_file.write(c_content)
output_file.close()
print('HTML converted to C string')
