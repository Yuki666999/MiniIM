USE miniim;

ALTER TABLE messages
ADD COLUMN IF NOT EXISTS client_message_id
VARCHAR(64)
CHARACTER SET ascii
COLLATE ascii_bin
NULL;

ALTER TABLE messages
ADD UNIQUE INDEX IF NOT EXISTS
uniq_sender_client_msg
(sender_id, client_message_id);
