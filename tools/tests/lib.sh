#!/bin/sh
#-
# SPDX-License-Identifier: BSD-2-Clause
#
# Copyright (c) 2026 fbsd-bt-update contributors
#
# Redistribution and use in source and binary forms, with or without
# modification, are permitted provided that the following conditions
# are met:
# 1. Redistributions of source code must retain the above copyright
#    notice, this list of conditions and the following disclaimer.
# 2. Redistributions in binary form must reproduce the above copyright
#    notice, this list of conditions and the following disclaimer in the
#    documentation and/or other materials provided with the distribution.
#
# THIS SOFTWARE IS PROVIDED BY THE AUTHOR AND CONTRIBUTORS ``AS IS'' AND
# ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
# IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE
# ARE DISCLAIMED.  IN NO EVENT SHALL THE AUTHOR OR CONTRIBUTORS BE LIABLE
# FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL
# DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS
# OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION)
# HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT
# LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY
# OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF
# SUCH DAMAGE.

#
# The helpers the tests in tools/tests share, sourced by each after it
# sets REPO.  Each test is a name: ok and no count it, and summary ends a
# suite with the counts, its status 0 only if none failed.
#
#   ok name / no name	count a pass or a failure, and print it
#   check name command...	passes when the command succeeds; on a
#			failure its output is shown
#   expect name status pattern command...
#			the command's exit status, and its output
#			(stdout and stderr) matching pattern
#   expect_not name pattern command...
#			the output does not match pattern
#
# Patterns are grep -E's extended regular expressions: write a literal
# + ? ( ) { } | . or * as [+] and so on.  Commands read /dev/null.
#

pass=0 fail=0

ok() { pass=$((pass + 1)); echo "ok   $*"; }
no() { fail=$((fail + 1)); echo "FAIL $*"; }

check() {
	_n=$1
	shift
	if _out=$("$@" < /dev/null 2>&1); then
		ok "$_n"
	else
		no "$_n:"
		echo "$_out" | sed 's/^/     /' | head -20
	fi
}

expect() {
	_n=$1 _st=$2 _pat=$3
	shift 3
	_out=$("$@" < /dev/null 2>&1)
	_got=$?
	if [ "$_got" -eq "$_st" ] && echo "$_out" | grep -Eq -- "$_pat"; then
		ok "$_n"
	else
		no "$_n: status $_got, output:"
		echo "$_out" | sed 's/^/     /'
	fi
}

expect_not() {
	_n=$1 _pat=$2
	shift 2
	if "$@" < /dev/null 2>&1 | grep -Eq -- "$_pat"; then
		no "$_n"
	else
		ok "$_n"
	fi
}

summary() {
	echo "$pass passed, $fail failed"
	[ "$fail" -eq 0 ]
}
