# SmtpMailerTests

Module comment for SmtpMailerTests.cpp.

The mail notification had no test at all: send_mail() needs a server, and Logging::notify_fatal()
is reached only through log_fatal(). SmtpSink (SmtpSink.md) supplies the server inside the test
process, so both layers are tested end to end - the SMTP dialogue and the decision whether to
send. Unix only, like the sink.

## port_nobody_listens_on

A port the kernel just handed out and that was closed again: nothing listens there, so the
connect fails at once and locally - no DNS, no timeout.

## unique

notify_again() remembers the last notified text in the singleton for 30 minutes and other
tests in the same process share it; a message that carries the pid and the test name can never
be mistaken for an earlier one.

## IncompleteAccountIsRefusedBeforeAnyConnection

The two guard clauses of send_mail() answer with their message and without touching the
network - the sink must not see a connection.

## MailReachesAPlainServerWithoutPassword

The whole happy path over a plain connection: envelope, UTF-8 subject as encoded word, UTF-8
body as base64 lines, the STARTTLS attempt before anything else, QUIT at the end.

## PasswordIsNeverSentWithoutTls

The security property of upgrade_to_tls(): a server that refuses STARTTLS gets no AUTH and no
mail when the account has credentials - a plain-text login would leak the password.

## FatalMailTest

Configures the notification against the sink and keeps the process-wide Logging state out of
the other tests (ScopedLoggingSetup.md). The log is redirected so FailedDeliveryIsLoggedAsAnError
can read what notify_fatal() logged.

## catalogue

Run alone, the test binary has no catalogue loaded and, in the C locale, gettext hands back the
bare message ids - "notification_failed" without its %1 and thus without the recipient the test
looks for. The fixture sets the locale (ScopedLocale.md#ScopedLocale) and loads the English
catalogue the way TranslationTests do and puts both back in TearDown; where no usable locale exists at all, only the recipient
assertion is left out, the rest of the test still runs.

## FatalErrorIsMailedToTheConfiguredAddress

log_fatal() sends synchronously (Logging.md#mail-sent-synchronously), so the mail is complete
once wait_for_connections() has seen the session end.

## TheSameFatalErrorIsMailedOnlyOnce

Logging.md#notify_again: the daemon repeats the same failing sync every cycle; the text is
compared without its timestamp, so the identical message stays silent while a different one goes
out.

## nothing-without-consent

Three ways to have nothing sent - notification off, no address, incomplete account - and each
one must leave the sink without a connection: an install must not mail anywhere unasked.

## SmtpTlsTest

A sink that offers STARTTLS with a certificate of its own (SmtpSink.md#StartTls). The mailer
checks certificates against OpenSSL's default store, and SSL_CERT_FILE names the file that
store is read from - so pointing it at the sink's certificate makes exactly this one server
trusted, for the length of one test.

## MailWithLoginGoesThroughTls

The way every real mail server asks for: STARTTLS, then AUTH LOGIN, then the mail. User and
password arrive unchanged and only after the handshake.

## UntrustedCertificateGetsNeitherPasswordNorMail

The same server without the trust: the handshake must fail and nothing may follow it. This is
the test that keeps the certificate check from being switched off unnoticed.

## CertificateForAnotherNameGetsNeitherPasswordNorMail

A trusted certificate that names only 127.0.0.1, reached as localhost: the handshake must fail
on the name. The other TLS tests connect by address and so check only the address branch of
SmtpMailer.md#certificate-name; this one checks the name branch.

## RejectedLoginIsReportedAndSendsNoMail

A wrong password is the most likely configuration mistake; the message must name it.

## FailedDeliveryIsLoggedAsAnError

The sender cannot log through the mailer (it would recurse), so notify_fatal() logs the failure
with the recipient and the server's answer; the fatal line itself is not lost either.

## OneAnswerServer

A server on the loopback address that takes one connection, sends the given bytes and closes
its side - what SmtpSink, which always speaks proper SMTP, cannot do (SmtpSink.md#SmtpSink).
It reads until the client closes, so the client never meets a reset connection instead of
the end of the answer.

## broken-answers

What is on the other end of the configured port need not be a mail server, and a mail server
may break off. Each case ends the attempt with a message that says what was wrong - nothing
at all, something that is not SMTP (quoted, since "HTTP" tells the user the port is the wrong
one), a line that never ends, a refusal in the greeting - and none of them throws or hangs.
