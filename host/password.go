// SPDX-License-Identifier: GPL-3.0-only

package main

import (
	"bufio"
	"crypto/pbkdf2"
	"crypto/sha256"
	"errors"
	"fmt"
	"os"
	"strings"

	"golang.org/x/term"
	"tinygo.org/x/bluetooth"
)

// The mouse's password (firmware/m240/src/config.c). The mouse stores a key derived from the
// password and checks it on every write that changes the mouse, which carries it: settings writes,
// the update command and these commands. Reads need no key.
var authCharUUID = mustUUID("aacb0012-7758-4ab2-a227-5f29afbf6455")

const (
	authSet    = 0x01 // + current key (zeros without a password) + new key
	authRemove = 0x02 // + key
	authCheck  = 0x03 // + key

	keyLen        = 8
	kdfIterations = 600000
)

// mouseAuth is the state of the mouse's password
type mouseAuth struct {
	char bluetooth.DeviceCharacteristic
	set  bool   // the mouse has a password
	wait int    // seconds until the mouse accepts keys again (after wrong ones)
	salt []byte // the mouse's chip ID
}

// openAuth reads the password state; nil without an error for firmware without passwords.
func openAuth(dev bluetooth.Device) (*mouseAuth, error) {
	svcs, err := dev.DiscoverServices([]bluetooth.UUID{configServiceUUID})
	if err != nil || len(svcs) == 0 {
		return nil, nil
	}
	chars, err := svcs[0].DiscoverCharacteristics([]bluetooth.UUID{authCharUUID})
	if err != nil || len(chars) == 0 {
		return nil, nil
	}
	a := &mouseAuth{char: chars[0]}
	return a, a.refresh()
}

// refresh reads format 1, flags (bit 0: password set), wait (s), salt (8 bytes).
func (a *mouseAuth) refresh() error {
	buf := make([]byte, 32)
	n, err := a.char.Read(buf)
	if err != nil {
		return fmt.Errorf("reading the password state: %w", err)
	}
	if n < 11 || buf[0] != 1 {
		return fmt.Errorf("unknown password state format %x", buf[:n])
	}
	a.set, a.wait, a.salt = buf[1]&1 != 0, int(buf[2]), append([]byte(nil), buf[3:11]...)
	return nil
}

func (a *mouseAuth) key(password string) []byte {
	k, err := pbkdf2.Key(sha256.New, password, append([]byte("Tree Fiddy"), a.salt...), kdfIterations, keyLen)
	if err != nil {
		panic(err)
	}
	return k
}

func (a *mouseAuth) waitError() error {
	return fmt.Errorf("the mouse refuses passwords for %d s after wrong ones: try again then", a.wait)
}

// command sends cmd + keys; a failure the mouse blames on the password is reported as such.
func (a *mouseAuth) command(cmd byte, keys ...[]byte) error {
	msg := []byte{cmd}
	for _, k := range keys {
		msg = append(msg, k...)
	}
	if _, err := a.char.Write(msg); err != nil {
		if a.refresh() == nil && a.wait > 0 {
			return errors.New("wrong password")
		}
		return err
	}
	return nil
}

// unlock asks for the mouse's password, if it has one, and checks it. It returns the key to append to
// writes that change the mouse: nil for a mouse without a password (or without password support).
func unlock(dev bluetooth.Device) ([]byte, error) {
	a, err := openAuth(dev)
	if err != nil || a == nil || !a.set {
		return nil, err
	}
	return a.unlock()
}

func (a *mouseAuth) unlock() ([]byte, error) {
	if a.wait > 0 {
		return nil, a.waitError()
	}
	pw, err := readPassword("Mouse password: ")
	if err != nil {
		return nil, err
	}
	k := a.key(pw)
	if err := a.command(authCheck, k); err != nil {
		return nil, err
	}
	return k, nil
}

// setPassword sets the mouse's first password, or changes it after asking for the current one
// (-set-password).
func setPassword(dev bluetooth.Device) error {
	a, err := openAuth(dev)
	if err != nil {
		return err
	}
	if a == nil {
		return errors.New("the mouse's firmware has no password support: update it first (-update)")
	}
	old, what := make([]byte, keyLen), "set"
	if a.set {
		if old, err = a.unlock(); err != nil {
			return err
		}
		what = "changed"
	}
	pw, err := readPassword("New password: ")
	if err != nil {
		return err
	}
	if pw == "" {
		return errors.New("the password must not be empty")
	}
	if isTerminal() {
		again, err := readPassword("New password again: ")
		if err != nil {
			return err
		}
		if again != pw {
			return errors.New("the passwords differ: nothing changed")
		}
	}
	if err := a.command(authSet, old, a.key(pw)); err != nil {
		return fmt.Errorf("setting the password: %w", err)
	}
	fmt.Printf("Password %s. Changing the mouse (-set, -update, passwords) now needs it.\n", what)
	return nil
}

// removePassword removes the mouse's password after asking for it (-remove-password).
func removePassword(dev bluetooth.Device) error {
	a, err := openAuth(dev)
	if err != nil {
		return err
	}
	if a == nil || !a.set {
		return errors.New("the mouse has no password")
	}
	k, err := a.unlock()
	if err != nil {
		return err
	}
	if err := a.command(authRemove, k); err != nil {
		return fmt.Errorf("removing the password: %w", err)
	}
	fmt.Println("Password removed.")
	return nil
}

var stdin = bufio.NewReader(os.Stdin)

func isTerminal() bool { return term.IsTerminal(int(os.Stdin.Fd())) }

// readPassword reads a password from the terminal without echo, or one line from standard input when
// it is not a terminal (scripts). Never from the command line, which other users can see.
func readPassword(prompt string) (string, error) {
	if isTerminal() {
		fmt.Fprint(os.Stderr, prompt)
		b, err := term.ReadPassword(int(os.Stdin.Fd()))
		fmt.Fprintln(os.Stderr)
		return string(b), err
	}
	line, err := stdin.ReadString('\n')
	if err != nil && line == "" {
		return "", errors.New("expected a password on standard input")
	}
	return strings.TrimRight(line, "\r\n"), nil
}
