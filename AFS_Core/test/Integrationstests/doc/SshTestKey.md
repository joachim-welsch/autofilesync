# SshTestKey

Module comment for SshTestKey.h.

## new_key

A fresh key of the given type for a test, with the library's default size. libssh 0.12
deprecates ssh_pki_generate for ssh_pki_generate_key, which takes the size from a context
(none: the default) and the curve of an ECDSA key from its type. Linux distributions still
ship older libssh without it; there the size is passed as ssh_pki_generate wants it - the
bits for RSA and ECDSA, nothing for Ed25519.
