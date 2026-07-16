<template>
	<div
		class="accounts-shell"
		:class="{ expanded: mode === 'expanded', isolated: mode === 'isolated' }"
	>
		<div
			v-if="mode !== 'isolated'"
			ref="button"
			class="button-base mt-2 px-3 py-2 bg-button-bg rounded-xl flex items-center gap-2 min-w-0"
			:class="{ expanded: mode === 'expanded' }"
			@click="toggleMenu"
		>
			<Transition name="account-avatar-swap" mode="out-in">
				<span :key="avatarKey" class="account-avatar-frame">
					<Avatar
						size="36px"
						:src="
							selectedAccount
								? avatarUrl
								: 'https://launcher-files.modrinth.com/assets/steve_head.png'
						"
					/>
				</span>
			</Transition>
			<div class="account-summary">
				<span class="account-title">
					<component
						:is="getAccountType(selectedAccount)"
						v-if="selectedAccount"
						class="vector-icon"
					/>
					{{
						selectedAccount ? selectedAccount.profile.name : formatMessage(messages.selectAccount)
					}}
				</span>
				<span class="text-secondary text-xs account-subtitle">{{
					formatMessage(messages.minecraftAccount)
				}}</span>
			</div>
			<DropdownIcon class="dropdown-icon shrink-0" />
		</div>
		<transition name="fade">
			<Card
				v-if="mode === 'isolated'"
				ref="card"
				class="account-card"
				:class="{ expanded: mode === 'expanded', isolated: mode === 'isolated' }"
			>
				<div v-if="selectedAccount" class="selected account">
					<Transition name="account-avatar-swap" mode="out-in">
						<span :key="avatarKey" class="account-avatar-frame small">
							<Avatar size="xs" :src="avatarUrl" />
						</span>
					</Transition>
					<div>
						<h4>
							<component :is="getAccountType(selectedAccount)" class="vector-icon" />
							{{ selectedAccount.profile.name }}
						</h4>
						<p>{{ formatMessage(messages.selected) }}</p>
					</div>
					<Button
						v-tooltip="formatMessage(messages.logOut)"
						icon-only
						color="raised"
						@click="logout(selectedAccount.profile.id)"
					>
						<TrashIcon />
					</Button>
				</div>
				<div v-else class="login-section account">
					<h4>{{ formatMessage(messages.notSignedIn) }}</h4>
					<Button
						v-tooltip="formatMessage(messages.logViaMicrosoft)"
						:disabled="microsoftLoginDisabled"
						icon-only
						@click="login()"
					>
						<MicrosoftIcon v-if="!microsoftLoginDisabled" />
						<SpinnerIcon v-else class="animate-spin" />
					</Button>
				</div>
				<div v-if="displayAccounts.length > 0" class="account-group">
					<div v-for="account in displayAccounts" :key="account.profile.id" class="account-row">
						<Button class="option account" @click="setAccount(account)">
							<Avatar :src="getAccountAvatarUrl(account)" class="icon" />
							<p class="account-type">
								<component :is="getAccountType(account)" class="vector-icon" />
								{{ account.profile.name }}
							</p>
						</Button>
						<Button
							v-tooltip="formatMessage(messages.logOut)"
							icon-only
							@click="logout(account.profile.id)"
						>
							<TrashIcon />
						</Button>
					</div>
				</div>
				<div v-if="accounts.length > 0" class="login-section account centered">
					<Button v-tooltip="formatMessage(messages.logViaMicrosoft)" icon-only @click="login()">
						<MicrosoftIcon v-if="!microsoftLoginDisabled" />
						<SpinnerIcon v-else class="animate-spin" />
					</Button>
				</div>
			</Card>
		</transition>
		<Teleport to="body">
			<transition name="fade">
				<Card
					v-if="mode !== 'isolated' && showCard"
					ref="card"
					class="account-card teleported"
					:class="{ expanded: mode === 'expanded' }"
					:style="teleportedCardStyle"
				>
					<div v-if="selectedAccount" class="selected account">
						<Transition name="account-avatar-swap" mode="out-in">
							<span :key="avatarKey" class="account-avatar-frame small">
								<Avatar size="xs" :src="avatarUrl" />
							</span>
						</Transition>
						<div>
							<h4>
								<component :is="getAccountType(selectedAccount)" class="vector-icon" />
								{{ selectedAccount.profile.name }}
							</h4>
							<p>{{ formatMessage(messages.selected) }}</p>
						</div>
						<Button
							v-tooltip="formatMessage(messages.logOut)"
							icon-only
							color="raised"
							@click="logout(selectedAccount.profile.id)"
						>
							<TrashIcon />
						</Button>
					</div>
					<div v-else class="login-section account">
						<h4>{{ formatMessage(messages.notSignedIn) }}</h4>
						<Button
							v-tooltip="formatMessage(messages.logViaMicrosoft)"
							:disabled="microsoftLoginDisabled"
							icon-only
							@click="login()"
						>
							<MicrosoftIcon v-if="!microsoftLoginDisabled" />
							<SpinnerIcon v-else class="animate-spin" />
						</Button>
					</div>
					<div v-if="displayAccounts.length > 0" class="account-group">
						<div v-for="account in displayAccounts" :key="account.profile.id" class="account-row">
							<Button class="option account" @click="setAccount(account)">
								<Avatar :src="getAccountAvatarUrl(account)" class="icon" />
								<p class="account-type">
									<component :is="getAccountType(account)" class="vector-icon" />
									{{ account.profile.name }}
								</p>
							</Button>
							<Button
								v-tooltip="formatMessage(messages.logOut)"
								icon-only
								@click="logout(account.profile.id)"
							>
								<TrashIcon />
							</Button>
						</div>
					</div>
					<div v-if="accounts.length > 0" class="login-section account centered">
						<Button v-tooltip="formatMessage(messages.logViaMicrosoft)" icon-only @click="login()">
							<MicrosoftIcon v-if="!microsoftLoginDisabled" />
							<SpinnerIcon v-else class="animate-spin" />
						</Button>
					</div>
				</Card>
			</transition>
		</Teleport>
	</div>
</template>

<script setup>
import {
	DropdownIcon,
	MicrosoftIcon as License,
	MicrosoftIcon,
	SpinnerIcon,
	TrashIcon,
} from '@modrinth/assets'
import { Avatar, Button, Card, injectNotificationManager } from '@modrinth/ui'
import { defineMessages, useVIntl } from '@vintl/vintl'
import { computed, onBeforeUnmount, onMounted, onUnmounted, ref, Teleport } from 'vue'

import { trackEvent } from '@/helpers/analytics'
import {
	get_default_user,
	login as login_flow,
	remove_user,
	set_default_user,
	users,
} from '@/helpers/auth'
import { process_listener } from '@/helpers/events'
import { getPlayerHeadUrl } from '@/helpers/rendering/batch-skin-renderer.ts'
import { get_available_skins } from '@/helpers/skins'
import { handleSevereError } from '@/store/error.js'

const { handleError } = injectNotificationManager()
const { formatMessage } = useVIntl()

const messages = defineMessages({
	selectAccount: { id: 'accounts-card.select-account', defaultMessage: 'Select account' },
	minecraftAccount: { id: 'accounts-card.minecraft-account', defaultMessage: 'Minecraft account' },
	selected: { id: 'accounts-card.selected', defaultMessage: 'Selected' },
	logOut: { id: 'accounts-card.log-out', defaultMessage: 'Log out' },
	notSignedIn: { id: 'accounts-card.not-signed-in', defaultMessage: 'Not signed in' },
	logViaMicrosoft: { id: 'accounts-card.log-via-microsoft', defaultMessage: 'Log via Microsoft' },
})

const props = defineProps({
	mode: {
		type: String,
		required: true,
		default: 'normal',
	},
})
const mode = computed(() => props.mode)

const emit = defineEmits(['change'])

const accounts = ref({})
const microsoftLoginDisabled = ref(false)
const defaultUser = ref()

function getAccountType() {
	return License
}

const equippedSkin = ref(null)
const headUrlCache = ref(new Map())
let skinRefreshRequest = 0

async function refreshValues() {
	defaultUser.value = await get_default_user().catch(handleError)
	accounts.value = await users().catch(handleError)
	await refreshEquippedSkin()
}

async function refreshEquippedSkin() {
	const request = ++skinRefreshRequest
	const accountId = defaultUser.value

	try {
		const skins = await get_available_skins()
		if (request !== skinRefreshRequest || accountId !== defaultUser.value) {
			return
		}

		equippedSkin.value = skins.find((skin) => skin.is_equipped)

		if (equippedSkin.value) {
			try {
				const headUrl = await getPlayerHeadUrl(equippedSkin.value)
				if (request !== skinRefreshRequest || accountId !== defaultUser.value) {
					return
				}
				headUrlCache.value.set(equippedSkin.value.texture_key, headUrl)
			} catch (error) {
				console.warn('Failed to get head render for equipped skin:', error)
			}
		}
	} catch {
		if (request !== skinRefreshRequest || accountId !== defaultUser.value) {
			return
		}
		equippedSkin.value = null
	}
}

function setLoginDisabled(value) {
	microsoftLoginDisabled.value = value
}

defineExpose({
	refreshValues,
	setLoginDisabled,
	microsoftLoginDisabled,
})
await refreshValues()

const microsoftAccounts = computed(() =>
	accounts.value.filter((account) => account.account_type === 'microsoft'),
)
const displayAccounts = computed(() =>
	microsoftAccounts.value.filter((account) => defaultUser.value !== account.profile.id),
)

const avatarUrl = computed(() => {
	if (equippedSkin.value?.texture_key) {
		const cachedUrl = headUrlCache.value.get(equippedSkin.value.texture_key)
		if (cachedUrl) {
			return cachedUrl
		}
		return `https://mc-heads.net/avatar/${equippedSkin.value.texture_key}/128`
	}
	if (selectedAccount.value?.profile?.id) {
		return `https://mc-heads.net/avatar/${selectedAccount.value.profile.id}/128`
	}
	return 'https://launcher-files.modrinth.com/assets/steve_head.png'
})

const avatarKey = computed(
	() => `${selectedAccount.value?.profile?.id ?? 'none'}:${avatarUrl.value}`,
)

function getAccountAvatarUrl(account) {
	if (
		account.profile.id === selectedAccount.value?.profile?.id &&
		equippedSkin.value?.texture_key
	) {
		const cachedUrl = headUrlCache.value.get(equippedSkin.value.texture_key)
		if (cachedUrl) {
			return cachedUrl
		}
	}
	return `https://mc-heads.net/avatar/${account.profile.id}/128`
}

const selectedAccount = computed(() =>
	microsoftAccounts.value.find((account) => account.profile.id === defaultUser.value),
)

async function setAccount(account) {
	const previousDefaultUser = defaultUser.value
	defaultUser.value = account.profile.id
	equippedSkin.value = null

	try {
		await set_default_user(account.profile.id)
		await refreshEquippedSkin()
	} catch (error) {
		defaultUser.value = previousDefaultUser
		await refreshEquippedSkin()
		handleError(error)
	}

	emit('change')
}

async function login() {
	microsoftLoginDisabled.value = true
	const loggedIn = await login_flow().catch(handleSevereError)

	if (loggedIn) {
		await setAccount(loggedIn)
		await refreshValues()
	}

	trackEvent('AccountLogIn')
	microsoftLoginDisabled.value = false
}

const logout = async (id) => {
	await remove_user(id).catch(handleError)
	await refreshValues()
	if (!selectedAccount.value && microsoftAccounts.value.length > 0) {
		await setAccount(microsoftAccounts.value[0])
		await refreshValues()
	} else {
		emit('change')
	}
	trackEvent('AccountLogOut')
}

const showCard = ref(false)
const card = ref(null)
const button = ref(null)
const teleportedCardStyle = ref({})

const updateCardPosition = () => {
	if (!button.value || mode.value === 'isolated') return
	const rect = button.value.getBoundingClientRect()
	const maxWidth = Math.min(352, window.innerWidth - 16)
	const rightPadding = 16
	const left = Math.min(
		Math.max(8, rect.right - maxWidth),
		window.innerWidth - maxWidth - rightPadding,
	)

	teleportedCardStyle.value = {
		top: `${rect.bottom + 8}px`,
		left: `${left}px`,
		width: `${maxWidth}px`,
	}
}
const handleClickOutside = (event) => {
	const elements = document.elementsFromPoint(event.clientX, event.clientY)
	if (
		card.value &&
		card.value.$el !== event.target &&
		!elements.includes(card.value.$el) &&
		!button.value.contains(event.target)
	) {
		toggleMenu(false)
	}
}

function toggleMenu(override = true) {
	if (showCard.value || !override) {
		showCard.value = false
	} else {
		showCard.value = true
		updateCardPosition()
	}
}

const unlisten = await process_listener(async (e) => {
	if (e.event === 'launched') {
		await refreshValues()
	}
})

onMounted(() => {
	window.addEventListener('click', handleClickOutside)
	window.addEventListener('resize', updateCardPosition)
	window.addEventListener('scroll', updateCardPosition, true)
	updateCardPosition()
})

onBeforeUnmount(() => {
	window.removeEventListener('click', handleClickOutside)
	window.removeEventListener('resize', updateCardPosition)
	window.removeEventListener('scroll', updateCardPosition, true)
})

onUnmounted(() => {
	unlisten()
})
</script>

<style scoped lang="scss">
.accounts-shell {
	position: relative;
	width: 100%;
	min-width: 0;

	&.isolated {
		display: contents;
	}
}

.selected {
	background: linear-gradient(
		180deg,
		color-mix(in srgb, var(--color-brand-highlight) 82%, transparent) 0%,
		color-mix(in srgb, var(--color-brand-highlight) 56%, var(--color-button-bg) 44%) 100%
	);
	border: 1px solid color-mix(in srgb, var(--color-brand) 28%, var(--glass-border) 72%);
	box-shadow: var(--shadow-card);
	border-radius: var(--radius-lg);
	color: var(--color-contrast);
	gap: 1rem;
	transition:
		transform 200ms cubic-bezier(0.22, 1, 0.36, 1),
		border-color 200ms cubic-bezier(0.22, 1, 0.36, 1),
		box-shadow 200ms cubic-bezier(0.22, 1, 0.36, 1);
}

.login-section {
	background: linear-gradient(
		180deg,
		color-mix(in srgb, var(--color-glass-bg-strong) 84%, var(--color-brand-highlight) 16%) 0%,
		color-mix(in srgb, var(--color-glass-bg) 90%, transparent) 100%
	);
	border: 1px solid color-mix(in srgb, var(--color-brand-highlight) 34%, var(--glass-border) 66%);
	box-shadow: var(--shadow-card);
	border-radius: var(--radius-lg);
	gap: 1rem;
	transition:
		transform 200ms cubic-bezier(0.22, 1, 0.36, 1),
		border-color 200ms cubic-bezier(0.22, 1, 0.36, 1),
		box-shadow 200ms cubic-bezier(0.22, 1, 0.36, 1);
}

.vector-icon {
	width: 12px;
	height: 12px;
	display: inline-block;
	vertical-align: middle;

	:deep(svg) {
		display: block;
		width: 12px;
		height: 12px;
	}
}

.dropdown-icon {
	width: 1.25rem;
	height: 1.25rem;
	display: block;
	flex-shrink: 0;
	transition:
		rotate 180ms cubic-bezier(0.22, 1, 0.36, 1),
		color 180ms cubic-bezier(0.22, 1, 0.36, 1);
}

.account-avatar-frame {
	display: grid;
	place-items: center;
	flex: 0 0 auto;
	transition:
		transform 220ms cubic-bezier(0.22, 1, 0.36, 1),
		filter 220ms cubic-bezier(0.22, 1, 0.36, 1);

	&.small {
		width: max-content;
	}
}

.account-title {
	display: inline-flex;
	align-items: center;
	gap: 0.5rem;
	line-height: 1.1;
	min-width: 0;
	white-space: nowrap;
	overflow: hidden;
	text-overflow: ellipsis;
	max-width: 100%;
}

.account-summary {
	display: flex;
	flex-direction: column;
	min-width: 0;
	flex: 1;
}

.account-subtitle {
	white-space: nowrap;
	overflow: hidden;
	text-overflow: ellipsis;
}

.account {
	width: max-content;
	display: flex;
	align-items: center;
	line-height: 1.1;
	text-align: left;
	padding: 0.5rem 1rem;
	transition:
		transform 180ms cubic-bezier(0.22, 1, 0.36, 1),
		background-color 180ms cubic-bezier(0.22, 1, 0.36, 1),
		border-color 180ms cubic-bezier(0.22, 1, 0.36, 1),
		box-shadow 180ms cubic-bezier(0.22, 1, 0.36, 1);

	h4,
	p {
		margin: 0;
	}
}

.account-card {
	position: absolute;
	display: flex;
	flex-direction: column;
	top: calc(100% + 0.5rem);
	right: 0;
	z-index: 40;
	gap: 0.5rem;
	padding: 1rem;
	border: 1px solid var(--glass-border);
	background: linear-gradient(
		180deg,
		color-mix(in srgb, var(--color-glass-bg-strong) 94%, var(--color-brand-highlight) 6%) 0%,
		var(--color-glass-bg-strong) 100%
	);
	box-shadow: var(--glass-shadow);
	width: min(22rem, calc(100vw - 2rem));
	user-select: none;
	-ms-user-select: none;
	-webkit-user-select: none;
	max-height: min(32rem, calc(100vh - 8rem));
	overflow-y: auto;
	transform-origin: top right;

	&::-webkit-scrollbar-track {
		border-top-right-radius: 1rem;
		border-bottom-right-radius: 1rem;
	}

	&::-webkit-scrollbar {
		border-top-right-radius: 1rem;
		border-bottom-right-radius: 1rem;
	}

	&.hidden {
		display: none;
	}

	&.expanded {
		left: 0;
		right: auto;
	}

	&.isolated {
		position: relative;
		left: 0;
		top: 0;
		right: auto;
		width: 100%;
		max-width: 100%;
	}
}

.accounts-title {
	font-size: 1.2rem;
	font-weight: bolder;
}

.centered {
	display: flex;
	gap: 1rem;
	margin: auto;
}

.account-group {
	width: 100%;
	display: flex;
	flex-direction: column;
	gap: 0.5rem;
}

.option {
	width: calc(100% - 2.25rem);
	background: color-mix(in srgb, var(--color-raised-bg) 88%, var(--color-brand-highlight) 12%);
	border: 1px solid color-mix(in srgb, var(--glass-border) 76%, var(--color-brand-highlight) 24%);
	color: var(--color-base);
	box-shadow: none;
	transition:
		transform 180ms cubic-bezier(0.22, 1, 0.36, 1),
		background 180ms cubic-bezier(0.22, 1, 0.36, 1),
		border-color 180ms cubic-bezier(0.22, 1, 0.36, 1),
		color 180ms cubic-bezier(0.22, 1, 0.36, 1);

	img {
		margin-right: 0.5rem;
	}

	&:hover {
		transform: translateY(-1px);
		background: color-mix(
			in srgb,
			var(--color-button-bg-hover) 82%,
			var(--color-brand-highlight) 18%
		);
		border-color: color-mix(in srgb, var(--color-brand) 32%, var(--glass-border) 68%);
		color: var(--color-contrast);
	}

	&:active {
		transform: translateY(0) scale(0.985);
	}
}

.icon {
	--size: 1.5rem !important;
}

.account-row {
	display: flex;
	flex-direction: row;
	gap: 0.5rem;
	vertical-align: center;
	justify-content: space-between;
	padding: 0.25rem 0.25rem 0.25rem 0;
	border-radius: var(--radius-lg);
	transition:
		background-color 180ms cubic-bezier(0.22, 1, 0.36, 1),
		transform 180ms cubic-bezier(0.22, 1, 0.36, 1);

	&:hover {
		background-color: color-mix(in srgb, var(--color-button-bg) 46%, transparent);
	}
}

.fade-enter-active,
.fade-leave-active {
	transition:
		opacity 0.25s ease,
		translate 0.25s ease,
		scale 0.25s ease;
}

.fade-enter-from,
.fade-leave-to {
	opacity: 0;
	translate: 0 -2rem;
	scale: 0.9;
}

.account-avatar-swap-enter-active,
.account-avatar-swap-leave-active {
	transition:
		opacity 180ms cubic-bezier(0.22, 1, 0.36, 1),
		transform 220ms cubic-bezier(0.22, 1, 0.36, 1),
		filter 220ms cubic-bezier(0.22, 1, 0.36, 1);
}

.account-avatar-swap-enter-from {
	opacity: 0;
	transform: translateY(4px) scale(0.88);
	filter: blur(2px);
}

.account-avatar-swap-leave-to {
	opacity: 0;
	transform: translateY(-4px) scale(0.94);
	filter: blur(2px);
}

.avatar-button {
	display: flex;
	align-items: center;
	gap: 0.5rem;
	color: var(--color-base);
	background-color: var(--color-button-bg);
	border-radius: var(--radius-md);
	width: 100%;
	padding: 0.5rem 0.75rem;
	text-align: left;

	&.expanded {
		border: 1px solid var(--color-divider);
		padding: 1rem;
	}
}

.avatar-text {
	margin: auto 0 auto 0.25rem;
	display: flex;
	flex-direction: column;
}

.text {
	width: 6rem;
	white-space: nowrap;
	overflow: hidden;
	text-overflow: ellipsis;
}

.accounts-text {
	display: flex;
	align-items: center;
	gap: 0.25rem;
	margin: 0;
}

.login-section.account {
	width: 100%;
	padding: 1rem 1rem 0.9rem;
	align-items: center;
	justify-content: space-between;

	h4 {
		margin: 0;
		font-size: 0.95rem;
		font-weight: 700;
		color: var(--color-contrast);
		letter-spacing: 0.01em;
	}
}

.button-base.mt-2 {
	background: linear-gradient(
		180deg,
		color-mix(in srgb, var(--color-glass-bg-strong) 90%, var(--color-brand-highlight) 10%) 0%,
		color-mix(in srgb, var(--color-glass-bg) 92%, transparent) 100%
	);
	border: 1px solid var(--glass-border);
	box-shadow: var(--shadow-card);
	transition:
		transform 180ms cubic-bezier(0.22, 1, 0.36, 1),
		background 180ms cubic-bezier(0.22, 1, 0.36, 1),
		border-color 180ms cubic-bezier(0.22, 1, 0.36, 1),
		box-shadow 180ms cubic-bezier(0.22, 1, 0.36, 1);

	&:hover {
		transform: translateY(-1px);
		border-color: color-mix(in srgb, var(--color-brand) 30%, var(--glass-border) 70%);
		box-shadow:
			var(--shadow-card),
			0 0 0 1px color-mix(in srgb, var(--color-brand) 12%, transparent);

		.dropdown-icon {
			rotate: -90deg;
			color: var(--color-contrast);
		}

		.account-avatar-frame {
			transform: scale(1.04);
			filter: saturate(1.08);
		}
	}

	&:active {
		transform: translateY(0) scale(0.985);
	}
}

.qr-code {
	background-color: white !important;
	border-radius: var(--radius-md);
}

.modal-body {
	display: flex;
	flex-direction: row;
	gap: var(--gap-lg);
	align-items: center;
	padding: var(--gap-xl);

	.modal-text {
		display: flex;
		flex-direction: column;
		gap: var(--gap-sm);
		width: 100%;

		h2,
		p {
			margin: 0;
		}

		.code-text {
			display: flex;
			flex-direction: row;
			gap: var(--gap-xs);
			align-items: center;

			.code {
				background-color: var(--color-bg);
				border-radius: var(--radius-md);
				border: solid 1px var(--color-button-bg);
				font-family: var(--mono-font);
				letter-spacing: var(--gap-md);
				color: var(--color-contrast);
				font-size: 2rem;
				font-weight: bold;
				padding: var(--gap-sm) 0 var(--gap-sm) var(--gap-md);
			}

			.btn {
				width: 2.5rem;
				height: 2.5rem;
			}
		}
	}
}

.button-row {
	display: flex;
	flex-direction: row;
}

.modal {
	position: absolute;
}

.code {
	color: var(--color-brand);
	padding: 0.05rem 0.1rem;
	// row not column
	display: flex;

	.card {
		background: var(--color-base);
		color: var(--color-contrast);
		padding: 0.5rem 1rem;
	}
}
</style>
