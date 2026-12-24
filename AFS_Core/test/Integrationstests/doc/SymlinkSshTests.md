# SymlinkSshTests

Module comment for SymlinkSshTests.cpp.

Symbolic links kept as links with one side behind SFTP (SyncLink.md#places). Every test is
skipped without the SSH test server (SshTest.md#SKIP_WITHOUT_SSH_SERVER). Unix only.

## SymlinkSshTest

The tree of SymlinkAsLinkTests, with directories open to everyone and readable files, because
the same paths are reached once as the test's user and once through "localhost" as the SSH
user. Deletions are permanent; the recycle bin of the test would outlive it. The mode is set
only after `Config::reset()`, which would otherwise put the recycle bin back.

## teardown

What the SSH user created belongs to that user, so the tree is first removed through the
server and then locally (SshTest.md#remove_remote_tree).

## LinkInfoOverSftpTellsLinkFileDirectoryAndNothingApart

The six answers of ssh_link_info(): a link to a file, to a directory, to nothing, a plain
file, a real directory and a name that is not there - all of them answers, none a failure.

## LinksAreCreatedOnAnSftpTargetWithTheirText

Four links to a server: relative to a file and to a directory, absolute into the tree, and
dangling. The texts are read locally from the same directory, which also proves the argument
order of the request (SyncFileSsh.md#links). The second pass is idle and nothing prepared or
parked is left.

## ChangedLinkReplacesTheOneOnTheSftpTarget

Park, rename into place and discard through SFTP.

## LinksOfAnSftpSourceArriveAsLinks

The other direction: the listing names the links, their text is fetched, and an absolute text
is made relative by the remote root.

## DeleteInTargetRemovesALinkOnTheSftpTarget

The reverse pass over a remote listing sees the link as a link and removes it, not what it
points to.

## TwoWaySyncWithAnSftpTargetCarriesAndDeletesLinks

With a state: a link deleted on the server goes locally, a new one on the server comes here.

## RealPathOverSftpResolvesALink

The server's own answer to where a path really lies, and none for a path that is not there.

## FollowModeEntersTheDirectoryLinksOfAnSftpSource

The mode "follow the link" with the source behind SFTP (SyncTree.md#followed-links): the
directory link is entered and the file link copied as content, which the default mode skips
over SSH. Two loops - one in the tree, one that closes behind the followed link - are not
entered, and a dead link on the server does not delete the file of its name in the target,
although "delete in target" is set.

## FileIsNotWrittenThroughALinkOnAnSftpTarget

SyncBase.md#target_usable for a target behind SFTP: a link on the server under the name of a
real source file, and one under the name of a real source directory. Without "delete in
target" both are errors and nothing lands where they point; with it both give way.

## WildcardSparesADirectoryLinkOfAnSftpSource

SyncBase.md#link_filtered: a listing over SFTP does not say what a link leads to, so the
server is asked for the link the wildcard would otherwise filter out.

## directory-item-follow

A directory item with an SFTP source (the other tests use trees): in follow mode a link to a
file arrives as a file with the content of its target (SyncDir.md#followed-file-links). A
link to a directory and a dangling link are left out, like the subdirectory itself - a
directory item does not descend.

## directory-item-as-link

The same item with links kept as links: the link arrives with its text, and the wildcard
leaves out what does not match, links and files alike.

## directory-item-special-file

A FIFO is neither file, directory nor link. It is not opened - reading it would block the
pass - and the pass says once that it left special files out (SyncBase.md#special-files).
