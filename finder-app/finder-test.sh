#!/bin/sh
# Tester script for assignment 1 and assignment 2
# Author: Siddhant Jajoo

set -e
set -u

NUMFILES=10
WRITESTR=AELD_IS_FUN
WRITEDIR=/tmp/aeld-data
if [ -f /etc/finder-app/conf/username.txt ]; then
	confdir=/etc/finder-app/conf
else
	confdir=conf
fi

if [ -f /etc/finder-app/conf/assignment.txt ]; then
	assignconfdir=/etc/finder-app/conf
else
	assignconfdir=../conf
fi

username=$(cat ${confdir}/username.txt)

if [ $# -lt 3 ]
then
	echo "Using default value ${WRITESTR} for string to write"
	if [ $# -lt 1 ]
	then
		echo "Using default value ${NUMFILES} for number of files to write"
	else
		NUMFILES=$1
	fi	
else
	NUMFILES=$1
	WRITESTR=$2
	WRITEDIR=/tmp/aeld-data/$3
fi

MATCHSTR="The number of files are ${NUMFILES} and the number of matching lines are ${NUMFILES}"

echo "Writing ${NUMFILES} files containing string ${WRITESTR} to ${WRITEDIR}"

rm -rf "${WRITEDIR}"

# create $WRITEDIR if not assignment1
assignment=`cat ${assignconfdir}/assignment.txt`

if [ $assignment != 'assignment1' ]
then
	mkdir -p "$WRITEDIR"

	#The WRITEDIR is in quotes because if the directory path consists of spaces, then variable substitution will consider it as multiple argument.
	#The quotes signify that the entire string in WRITEDIR is a single string.
	#This issue can also be resolved by using double square brackets i.e [[ ]] instead of using quotes.
	if [ -d "$WRITEDIR" ]
	then
		echo "$WRITEDIR created"
	else
		exit 1
	fi
fi
#echo "Removing the old writer utility and compiling as a native application"
#make clean
#make

# Check for writer and finder.sh in /usr/bin (target) or current directory (host)
if [ -x /usr/bin/writer ]; then
    WRITER_APP=/usr/bin/writer
else
    WRITER_APP=./writer
fi

if [ -x /usr/bin/finder.sh ]; then
    FINDER_APP=/usr/bin/finder.sh
else
    FINDER_APP=./finder.sh
fi

for i in $( seq 1 $NUMFILES)
do
	${WRITER_APP} "$WRITEDIR/${username}$i.txt" "$WRITESTR"
done

OUTPUTSTRING=$(${FINDER_APP} "$WRITEDIR" "$WRITESTR")

# Write output to /tmp/assignment4-result.txt
echo ${OUTPUTSTRING} > /tmp/assignment4-result.txt

# remove temporary directories
rm -rf /tmp/aeld-data

set +e
echo ${OUTPUTSTRING} | grep "${MATCHSTR}"
if [ $? -eq 0 ]; then
	echo "success"
	exit 0
else
	echo "failed: expected  ${MATCHSTR} in ${OUTPUTSTRING} but instead found"
	exit 1
fi
