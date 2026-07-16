import type { ComputedRef, Ref } from 'vue'
import { computed, ref, watch } from 'vue'

import type { ContentItem } from '../types'

const CLIENT_ONLY_ENVIRONMENTS = new Set([
	'client_only',
	'client_only_server_optional',
	'singleplayer_only',
])

export function isClientOnlyEnvironment(env?: string | null): boolean {
	return !!env && CLIENT_ONLY_ENVIRONMENTS.has(env)
}

export interface ContentFilterOption {
	id: string
	label: string
}

export interface ContentFilterConfig {
	showTypeFilters?: boolean
	showUpdateFilter?: boolean
	showClientOnlyFilter?: boolean
	isPackLocked?: Ref<boolean>
	formatProjectType?: (type: string) => string
	updateFilterLabel?: string
	clientOnlyFilterLabel?: string
	disabledFilterLabel?: string
	defaultTypeFilter?: Ref<string | null> | ComputedRef<string | null>
}

export function useContentFilters(items: Ref<ContentItem[]>, config?: ContentFilterConfig) {
	const selectedFilters = ref<string[]>([])

	const filterOptions = computed<ContentFilterOption[]>(() => {
		const options: ContentFilterOption[] = []

		if (config?.showTypeFilters) {
			const frequency = items.value.reduce((map: Record<string, number>, item) => {
				map[item.project_type] = (map[item.project_type] || 0) + 1
				return map
			}, {})
			const types = Object.keys(frequency).sort((a, b) => frequency[b] - frequency[a])
			for (const type of types) {
				const label = config.formatProjectType ? config.formatProjectType(type) : type
				options.push({ id: type, label })
			}
		}

		if (
			config?.showUpdateFilter &&
			!config?.isPackLocked?.value &&
			items.value.some((m) => m.has_update)
		) {
			options.push({ id: 'updates', label: config?.updateFilterLabel ?? 'Updates' })
		}

		if (
			config?.showClientOnlyFilter &&
			items.value.some((m) => isClientOnlyEnvironment(m.environment))
		) {
			options.push({ id: 'client-only', label: config?.clientOnlyFilterLabel ?? 'Client-only' })
		}

		if (items.value.some((m) => !m.enabled)) {
			options.push({ id: 'disabled', label: config?.disabledFilterLabel ?? 'Disabled' })
		}

		return options
	})

	watch(
		[filterOptions, () => config?.defaultTypeFilter?.value],
		() => {
			if (filterOptions.value.length === 0) {
				selectedFilters.value = []
				return
			}

			const optionIds = new Set(filterOptions.value.map((option) => option.id))
			const current = selectedFilters.value[0]
			if (current && optionIds.has(current)) return

			const typeIds = new Set(items.value.map((item) => item.project_type))
			const preferred = config?.defaultTypeFilter?.value
			const initial =
				(preferred && optionIds.has(preferred) ? preferred : undefined) ??
				filterOptions.value.find((option) => typeIds.has(option.id))?.id ??
				filterOptions.value[0].id
			selectedFilters.value = [initial]
		},
		{ immediate: true },
	)

	function selectFilter(filterId: string) {
		selectedFilters.value = [filterId]
	}

	function applyFilters(source: ContentItem[]): ContentItem[] {
		if (selectedFilters.value.length === 0) return source
		return source.filter((item) => {
			for (const filter of selectedFilters.value) {
				if (filter === 'updates' && item.has_update) return true
				if (filter === 'disabled' && !item.enabled) return true
				if (filter === 'client-only' && isClientOnlyEnvironment(item.environment)) return true
				if (item.project_type === filter) return true
			}
			return false
		})
	}

	return { selectedFilters, filterOptions, selectFilter, applyFilters }
}
