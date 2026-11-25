# ScopedConfig

Module comment for ScopedConfig.h.

## ScopedConfig

Config is one object for the whole test process. The guard empties it when it is made and when
it ends, and gives it back the file name it had. A test that fills Config and empties it in
its last line leaves the items, accounts and settings to every later test as soon as an
assertion ends it early; with the guard as a local variable or a member of the fixture the
test starts with an empty Config whatever ran before, and leaves one whatever happens in it.
