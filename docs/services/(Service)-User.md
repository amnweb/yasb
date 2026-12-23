# User

`import Yasb`

The person signed in to Windows: their name, email, account type and account picture. Read once and shared by all
User objects.

## User

### Properties

#### name : string `read-only`

The user's display name, or the account name when there is none.

#### email : string `read-only`

The account's email address. `""` when Windows has none.

#### accountType : string `read-only`

`Administrator` or `Standard User`.

#### picture : url `read-only`

The user's account picture, in its largest size, or Windows' default user picture. Empty when neither is found.

User has no functions or signals.

## Used by

YASB's own Power menu widget, listed in [Widgets](./Widgets).
