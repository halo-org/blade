import re, sys
source = sys.stdin.buffer.read()
digits = re.sub(rb"[#;][^\r\n]*|\s", b"", source)
image = bytes.fromhex(digits.decode("ascii"))
sys.stdout.buffer.write(image)
