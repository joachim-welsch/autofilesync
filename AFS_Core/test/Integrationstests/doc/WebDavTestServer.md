# WebDavTestServer

Module comment for WebDavTestServer.h / WebDavTestServer.cpp.

## WebDavTestServer

Starts test/tools/webdavTestServer.py as a child process serving one directory and stops it in
the destructor. The server asks for the user and password given here. The GUI tests use the
class as well, which is why it does not include the precompiled header of the integration
tests.

## script

The script is found relative to this source file, so the class needs no definition from the
build of the test program that uses it.

## port

The server binds to a free port and prints it as its first line; the constructor returns once
that line has arrived, so the server is ready when the test goes on. No line means the server
did not start, and running() is false.

## windows-python

Windows has no python3 on the PATH as a rule: the installer of python.org brings the launcher
py and python.exe, and python3.exe is often only the alias of the Store that starts nothing.
The candidates are tried in this order until one of them prints a port; one that is missing or
ends without a port is passed over. Without any Python running() is false and the tests are
skipped, as elsewhere.

## windows-quoting

CreateProcessW takes one command line, which Python splits again by the rules of the C runtime:
an argument with a space, tab or quote is put in quotes, a quote inside is escaped with a
backslash, and backslashes are doubled only in front of a quote, including the closing one.

## windows-handles

The server gets a handle list naming its output pipe and the null device and nothing else. A
child that inherits every inheritable handle would keep the redirected output of the test
program open for as long as it lives (GUI-Tests UsbPhone.md#inherited-handles). Errors of the
server go to the null device: nobody reads them, and a pipe nobody reads would fill and stop
the server.

## windows-job

The launcher py starts the real python.exe as a child of its own, so ending the process that
was started would leave the server running. The process is therefore put into a job before it
runs a single instruction (started suspended), and the job ends everything in it when its
handle is closed - also when the test program dies without reaching the destructor. The
destructor ends the job itself and waits until no process is left in it, so the port and the
files of the served directory are free when it returns. Waiting for the started process alone
is not enough: the launcher is gone a moment before python.exe, and a request in that moment
is still accepted by the dying server and then reset instead of refused.

## PythonTestServer

The part both test servers share: start a script from test/tools as a child process, read its
port, stop it in the destructor.

## GoogleDriveTestServer

Starts test/tools/googleDriveTestServer.py, a stand-in for Google's sign-in and Drive API that
keeps its files in memory. It accepts the client and the refresh token named here.

## visit_like_a_browser

Fetches an address and follows redirects, discarding the pages. That is all the browser does
during a sign-in when the user agrees.

## nextcloud-layout

With this layout the server serves its directory below NEXTCLOUD_PREFIX only and answers every
other address with 405, as the web page of a Nextcloud answers a PROPFIND.

## OneDriveTestServer

Starts test/tools/oneDriveTestServer.py, a stand-in for Microsoft's sign-in and the OneDrive
part of Microsoft Graph that keeps its files in memory. It accepts the client and the refresh
token named here and issues a new refresh token with every access token.

## DropboxTestServer

Starts test/tools/dropboxTestServer.py, a stand-in for Dropbox's sign-in and the files part of
its API that keeps its files in memory. It accepts the app key and the refresh token named here
and redirects only to the registered ports.

## S3TestServer

Starts test/tools/s3TestServer.py, a stand-in for an S3 service that keeps two buckets in
memory and answers only requests with a valid signature for the keys and the region named
here.

## ranges

All five servers answer a GET with a Range header with 206 and the part asked for. The
WebDAV server can be started without that; it then sends the whole file with 200, as HTTP
allows a server to.

## told

All five servers take `PUT /__test/answer[?status=N][&method=M][&after=K][&token=1]`: the
body is what the next request gets, whatever it asks, and only that one. With a method it
is the next request of that method, with `after` the one behind K such requests, so that a
later step of an operation can be hit; with `token` it is the token request, which is left
alone otherwise. The token request and
the paths below /__test are left alone. This is how a test lets a server talk nonsense
without a second server.

## short-body

A request whose body ends before the announced length is refused by all five servers, as a
real server does, instead of storing what came. A stopped upload would otherwise leave half
a file on the server that passes for the file.

## SshFaultProxy

Starts `tools/sshFaultProxy.py`, which passes an SSH connection on to the SSH test server
and ends it when a test says so: after so many bytes towards the server or from it, and
for good until it is healed. `url()` is the control side; the port an account has to name
is asked there (`GET /__test/port`). The traffic is encrypted, so the proxy cannot answer
wrongly, only break the line - which is the fault a network has.
