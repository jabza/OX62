# The prompt in Terminal and over SSH: /etc/profile.d/ox62.sh
# First it puts right what the last program may have left behind, or what was in a file that isn't text: letters that turn
# into pieces of frames, colours, and no cursor.
PS1='\[\033(B\033[m\017\033[?25h\]\u@\h:\w\$ '
