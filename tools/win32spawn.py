#
# File      : win32spawn.py
# This file is part of RT-Thread RTOS
# COPYRIGHT (C) 2006 - 2025, RT-Thread Development Team
#
#  This program is free software; you can redistribute it and/or modify
#  it under the terms of the GNU General Public License as published by
#  the Free Software Foundation; either version 2 of the License, or
#  (at your option) any later version.
#
#  This program is distributed in the hope that it will be useful,
#  but WITHOUT ANY WARRANTY; without even the implied warranty of
#  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
#  GNU General Public License for more details.
#
#  You should have received a copy of the GNU General Public License along
#  with this program; if not, write to the Free Software Foundation, Inc.,
#  51 Franklin Street, Fifth Floor, Boston, MA 02110-1301 USA.
#
# Change Logs:
# Date           Author       Notes
# 2015-01-20     Bernard      Add copyright information
#

import os
import subprocess
import tempfile

# CreateProcess rejects a command line longer than 32767 characters.
_WIN32_CMDLINE_LIMIT = 32000

# GNU tools that read '@file' as a response file. Other programs (python,
# cmd built-ins, ...) would take the '@' argument literally.
_GNU_RESPONSE_FILE_TOOLS = frozenset((
    'gcc', 'g++',
    'ar', 'ld', 'objcopy', 'objdump', 'size', 'nm', 'strip', 'ranlib',
))

def _supports_response_file(cmd):
    name = os.path.basename(cmd).lower()
    if name.endswith('.exe'):
        name = name[:-4]
    return name in _GNU_RESPONSE_FILE_TOOLS or any(
        name.endswith('-' + tool) for tool in _GNU_RESPONSE_FILE_TOOLS)

def _resolve_command(cmd, path):
    cmd = cmd.strip('"')
    # CreateProcess searches the current directory before PATH, so keep it
    # first; fall back to the action's PATH only, never the parent's.
    directories = ['']
    if not os.path.dirname(cmd):
        directories += path.split(os.pathsep)
    for directory in directories:
        candidate = os.path.join(directory.strip('"'), cmd)
        candidates = [candidate] if os.path.splitext(cmd)[1] else [candidate + '.exe', candidate]
        for executable in candidates:
            if os.path.isfile(executable):
                return os.path.abspath(executable)
    raise FileNotFoundError(2, 'Executable not found in action PATH', cmd)

def _windows_argv(cmdline):
    # Split a command line the way the Windows CRT (and thus gcc.exe) does:
    # a run of 2n backslashes before '"' becomes n backslashes plus a quote
    # toggle, a run of 2n+1 becomes n backslashes plus a literal quote.
    args = []
    i, length = 0, len(cmdline)
    while True:
        while i < length and cmdline[i] in ' \t':
            i += 1
        if i >= length:
            return args
        arg = []
        in_quotes = False
        while i < length:
            c = cmdline[i]
            if c == '\\':
                j = i
                while j < length and cmdline[j] == '\\':
                    j += 1
                count = j - i
                if j < length and cmdline[j] == '"':
                    arg.append('\\' * (count // 2))
                    if count % 2:
                        arg.append('"')
                    elif in_quotes and j + 1 < length and cmdline[j + 1] == '"':
                        arg.append('"')
                        in_quotes = False
                        j += 1
                    else:
                        in_quotes = not in_quotes
                    i = j + 1
                else:
                    arg.append('\\' * count)
                    i = j
            elif c == '"':
                if in_quotes and i + 1 < length and cmdline[i + 1] == '"':
                    arg.append('"')
                    in_quotes = False
                    i += 1
                else:
                    in_quotes = not in_quotes
                i += 1
            elif c in ' \t' and not in_quotes:
                break
            else:
                arg.append(c)
                i += 1
        args.append(''.join(arg))

def _response_file_arg(arg):
    # GCC's @file reader (buildargv) always treats '\' as an escape
    # character, so backslashes and quotes must be escaped; whitespace
    # (buildargv splits on all of it) and quote characters need a group.
    arg = arg.replace('\\', '\\\\').replace('"', '\\"')
    if not arg or "'" in arg or any(c.isspace() for c in arg):
        arg = '"' + arg + '"'
    return arg

def _write_response_file(args):
    fd, path = tempfile.mkstemp(prefix='rtthread-', suffix='.rsp')
    try:
        # MinGW's narrow argv uses the Windows ANSI code page, even when
        # Python runs in UTF-8 mode.
        with os.fdopen(fd, 'w', encoding='mbcs') as f:
            argv = _windows_argv(' '.join(args))
            f.write(' '.join(_response_file_arg(arg) for arg in argv))
        return path
    except BaseException:
        os.remove(path)
        raise

class Win32Spawn:
    def __init__(self, gnu_response_file=False):
        self.gnu_response_file = gnu_response_file

    def spawn(self, sh, escape, cmd, args, env):
        # deal with the cmd build-in commands which cannot be used in
        # subprocess.Popen
        if cmd == 'del':
            for f in args[1:]:
                try:
                    os.remove(f)
                except Exception as e:
                    print('Error removing file: ' + e)
                    return -1
            return 0

        newargs = ' '.join(args[1:])
        cmdline = cmd + " " + newargs

        rsp = None
        try:
            _e = dict([(k, str(v)) for k, v in env.items()])
            exe = _resolve_command(cmd, _e['PATH'])
            if (self.gnu_response_file and _supports_response_file(exe)
                    and len(cmdline) > _WIN32_CMDLINE_LIMIT):
                rsp = _write_response_file(args[1:])
                cmdline = subprocess.list2cmdline([exe, '@' + rsp])
            else:
                cmdline = subprocess.list2cmdline([exe]) + ' ' + newargs

            proc = subprocess.Popen(cmdline, env=_e, shell=False, executable=exe)
            return proc.wait()
        except OSError as e:
            print('Error in calling command:' + cmd)
            print('Exception: ' + str(e))
            if e.errno == 2 and getattr(e, 'winerror', None) != 206:
                print ("\nPlease check Toolchains PATH setting.\n")
            return e.errno
        finally:
            if rsp is not None:
                try:
                    os.remove(rsp)
                except OSError:
                    pass
