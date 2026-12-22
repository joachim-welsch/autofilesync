# SmtpMailer

Module comment for the module `utilities.smtp_mailer` (SmtpMailer.cppm / SmtpMailer.cpp).

## SmtpAccount

Mail server and sender identity, as configured under "Logging" in the config file. Kept out of
Logging so the SMTP code can be used (and tested) without the logger singleton.

## send_mail

Sends one mail synchronously; returns an empty string on success, otherwise the reason. Failures
are returned instead of logged because the only caller is the logger itself - logging from here
would recurse. The body is UTF-8 and stays a narrow string on purpose: it comes from the log
line, which is UTF-8 already, and the detour through wstring loses every non-ASCII character on
Windows.

## plaintext-without-password

A server that refuses STARTTLS still gets the mail when the account has no password: a relay on
the local network often has no certificate, and a notification that never arrives helps nobody.
The session remembers that it went unencrypted and send_mail() reports it in MailResult, so the
caller can say so in the log - the mailer itself must not log (see send_mail).

## sealed_password

The stored ciphertext of a password that could not be decrypted, kept so that a save does not
replace it with an empty one; see SshAccount.md#sealed_password_. A dialog that builds a new
account leaves it empty, so a password typed in again takes its place.

## certificate-name

The handshake accepts the server's certificate only if it names the host the account gives.
OpenSSL 4 replaces SSL_set1_host, which took a name or an address, by SSL_set1_dnsname and
SSL_set1_ipaddr, so the host is told apart with inet_pton first; trying SSL_set1_ipaddr and
falling back would leave an error on OpenSSL's queue, which SSL_get_error expects empty.
OpenSSL 3 (Linux distributions, vcpkg) keeps SSL_set1_host. If the name cannot be set, the
connection is not made: the handshake would then accept a certificate for any name.
