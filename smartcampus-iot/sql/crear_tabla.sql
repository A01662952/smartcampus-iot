CREATE DATABASE tc1004b;

GO


USE tc1004b;


CREATE TABLE prj (

id INT IDENTITY(1,1) PRIMARY KEY,

timestamp DATETIME NOT NULL,

sensor VARCHAR(25) NULL,

value REAL NULL);


INSERT INTO prj (timestamp, sensor, value)

VALUES (GETDATE(), 'sensor', 0.0);