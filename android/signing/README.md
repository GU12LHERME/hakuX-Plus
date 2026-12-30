# Signing

`hakux-plus-public.jks` signs hakuX Plus's builds so that each one installs over
the last. Like Android's debug key it is public on purpose (its passwords are
all `hakuxplus`): it shows that two builds share a key, not who made them.
Install only the APKs of this repository's Releases page.

A build with the repository secrets `PLUS_KEYSTORE_B64`, `PLUS_KEYSTORE_PASSWORD`,
`PLUS_KEY_ALIAS` and `PLUS_KEY_PASSWORD` set is signed with that private key
instead. Android doesn't install an app over one signed with another key, so
changing keys means reinstalling (export the saves first).
