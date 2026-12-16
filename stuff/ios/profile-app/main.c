/* An app that does nothing. "scripts/ios-device.sh deploy --renew-profile"
 * builds a copy of it, so that Xcode makes the provisioning profile of the
 * game's bundle identifier. It is never installed and never run: it would
 * replace the game. */
int
main(void)
{
	return 0;
}
